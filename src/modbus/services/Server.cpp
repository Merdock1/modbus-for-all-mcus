#include "Server.h"
#include "../core/Pdu.h"
namespace modbus {
namespace {
#if MODBUS_ENABLE_DIAGNOSTICS
uint8_t sendEventFor(Result result) {
    uint8_t event = 0x40;  // send event
    if (result == Result::IllegalFunction || result == Result::IllegalAddress ||
        result == Result::IllegalValue) event |= 0x01;
    else if (result == Result::ServerFailure) event |= 0x02;
    else if (result == Result::Acknowledge || result == Result::ServerBusy) event |= 0x04;
    else if (result == Result::MemoryParity) event |= 0x08;
    return event;
}
#endif
AuthRequest buildAuthRequest(const Frame& frame) {
    AuthRequest request;
    if (frame.size == 0) return request;
    request.function = frame.pdu[0];
    switch (request.function) {
        case 0x01:
        case 0x02:
        case 0x03:
        case 0x04:
            if (frame.size >= 5) {
                request.hasAddress = true;
                request.readAddress = readU16(frame.pdu + 1);
                request.readCount = readU16(frame.pdu + 3);
            }
            break;
        case 0x05:
        case 0x06:
            if (frame.size >= 5) {
                request.hasAddress = true;
                request.isWrite = true;
                request.writeAddress = readU16(frame.pdu + 1);
                request.writeCount = 1;
            }
            break;
        case 0x0F:
        case 0x10:
            if (frame.size >= 5) {
                request.hasAddress = true;
                request.isWrite = true;
                request.writeAddress = readU16(frame.pdu + 1);
                request.writeCount = readU16(frame.pdu + 3);
            }
            break;
        case 0x16:
            if (frame.size >= 5) {
                request.hasAddress = true;
                request.isWrite = true;
                request.writeAddress = readU16(frame.pdu + 1);
                request.writeCount = 1;
            }
            break;
        case 0x17:
            if (frame.size >= 10) {
                request.hasAddress = true;
                request.isWrite = true;
                request.readAddress = readU16(frame.pdu + 1);
                request.readCount = readU16(frame.pdu + 3);
                request.writeAddress = readU16(frame.pdu + 5);
                request.writeCount = readU16(frame.pdu + 7);
            }
            break;
        case 0x15:
            request.isWrite = true;
            break;
        default:
            break;
    }
    return request;
}
}

Server::Server(Port& port, RegisterBank& bank, uint8_t unit, DeviceHooks* hooks)
    : port_(port), bank_(bank), unit_(unit), hooks_(hooks) {
    state_.isAscii = port_.isAsciiLine();
}
bool Server::begin() {
    // A serial server must have a real slave address.  Remember the failure:
    // silently answering every address after a rejected begin() is worse than
    // doing nothing at all.
    if (port_.isSerialLine() && (unit_ == 0 || unit_ > 247)) {
        blocked_ = true;
        return false;
    }
    blocked_ = !port_.begin();
    return !blocked_;
}
bool Server::begin(uint32_t baud, uint32_t config) {
    if (!port_.configureSerial(baud, config)) {
        blocked_ = true;
        return false;
    }
    return begin();
}
bool Server::setUnit(uint8_t unit) {
    // Same rule as begin(): a serial server answers one real address.  On TCP a
    // unit of 0 means "answer every unit" and stays valid.  A rejected value
    // leaves the previous address in place, so the server never turns into a
    // wildcard by accident.
    if (port_.isSerialLine() && (unit == 0 || unit > 247)) return false;
    unit_ = unit;
    return true;
}
void Server::task() {
    if (blocked_) return;
    port_.task();
    const PortStats& portStats = port_.stats();
    if (portStats.rxFrames > lastRxFrames_) {
        state_.counters[0] = static_cast<uint16_t>(state_.counters[0] + (portStats.rxFrames - lastRxFrames_));
        lastRxFrames_ = portStats.rxFrames;
    }
    const uint32_t portErrors = portStats.crcErrors + portStats.framingErrors + portStats.protocolErrors;
    // Overruns are cumulative in PortStats.  FC08/0x14 and 0x0A clear the
    // diagnostic counter, so copy only the delta; a port reset (value smaller
    // than the last seen) resynchronizes from zero.
    if (portStats.overrunErrors < lastOverrunErrors_) {
        state_.counters[7] = 0;
        lastOverrunErrors_ = portStats.overrunErrors;
    } else if (portStats.overrunErrors > lastOverrunErrors_) {
        state_.counters[7] = static_cast<uint16_t>(
            state_.counters[7] + (portStats.overrunErrors - lastOverrunErrors_));
        lastOverrunErrors_ = portStats.overrunErrors;
    }
    if (portErrors > lastPortErrors_) {
        state_.counters[1] = static_cast<uint16_t>(state_.counters[1] + (portErrors - lastPortErrors_));
#if MODBUS_ENABLE_DIAGNOSTICS
        state_.addEvent(0x82);  // receive event + communication error
#endif
        lastPortErrors_ = portErrors;
    }
    while (Frame* framePtr = port_.receive()) {
        Frame& frame = *framePtr;
        // A server reached directly over TCP/IP is addressed by its IP address,
        // so the Unit Identifier carries no meaning for it.  The Messaging on
        // TCP/IP Implementation Guide (V1.0b, 4.4.1.2) says 0xFF is the value to
        // use and that "the value 0 is also accepted to communicate directly to
        // a MODBUS/TCP device".  Both are answered whatever unit the sketch set.
        // On a serial line 0 stays the broadcast address: no answer.
        const bool directTcpAnyUnit =
            !port_.isSerialLine() && (frame.unit == 0xFF || frame.unit == 0x00);
        if (unit_ != 0 && frame.unit != unit_ && !frame.broadcast && !directTcpAnyUnit) {
            ++stats_.ignored;
            continue;
        }
        if (frame.size == 0) {
            ++stats_.ignored;
            continue;
        }
        ++stats_.requests;
#if MODBUS_ENABLE_DIAGNOSTICS
        uint8_t receiveEvent = 0x80;
        if (frame.broadcast) receiveEvent |= 0x40;
        if (state_.listenOnly) receiveEvent |= 0x20;
        state_.addEvent(receiveEvent);
#endif
        if (!portStats.rxFrames) ++state_.counters[0];  // fallback for fake ports
        ++state_.counters[3];  // messages addressed to this server
        const uint8_t function = frame.pdu[0];
        if (frame.broadcast && !isBroadcastWrite(function)) {
            // MODBUS over Serial Line V1.02, 2.1: a broadcast is necessarily a
            // write; anything else is not executed (and never answered).
            ++stats_.ignored;
            continue;
        }
        if (state_.listenOnly) {
            const uint16_t sub = (frame.size >= 3) ? readU16(frame.pdu + 1) : 0xFFFF;
            if (function != 0x08 || sub != 0x0001) {
                ++stats_.ignored;
                continue;
            }
            const uint8_t previousDelimiter = state_.asciiDelimiter;
            Pdu::process(frame, bank_, hooks_, &state_);
            frame.size = 0;  // restart is processed without a response in listen-only
            if (state_.asciiDelimiter != previousDelimiter) port_.setAsciiDelimiter(state_.asciiDelimiter);
            continue;
        }
#if MODBUS_ENABLE_ON_WRITE
        // Capture the write range before Pdu::process overwrites the request
        // with the response.  The callback runs after the response is sent.
        AuthRequest writeInfo;
        if (writeCallback_) writeInfo = buildAuthRequest(frame);
#endif
        RequestInfo info;
        info.unit = frame.unit;
        info.function = function;
        if (frame.size >= 3) info.address = readU16(frame.pdu + 1);
        PeerInfo peer;
        port_.peerInfo(frame.peer, peer);
        bool authorized = true;
        // MODBUS Application Protocol V1.1b3, 6.7, 6.9, 6.10 and 6.13: functions 07,
        // 11 (0x0B), 12 (0x0C) and 17 (0x11) are "Serial Line only".  A server reached
        // over TCP answers them with exception 01, like any function it does not have.
        // Function 08 stays: the TCP conformance test (V3.0, section 9) exercises it.
        // A gateway forwards them to its serial line without going through here.
        if (!port_.isSerialLine() && (function == 0x07 || function == 0x0B ||
                                      function == 0x0C || function == 0x11)) {
            authorized = false;
        } else if (authorizeRequestCallback_ || authorizePeerCallback_ || authorizeCallback_) {
            const AuthRequest auth = buildAuthRequest(frame);
            if (authorizeRequestCallback_) {
                authorized = authorizeRequestCallback_(authorizeRequestContext_, peer, auth);
            } else {
                const auto checkAddress = [&](uint16_t address) {
                    return authorizePeerCallback_
                        ? authorizePeerCallback_(authorizePeerContext_, peer, function, address)
                        : authorizeCallback_(authorizeContext_, frame.peer, function, address);
                };
                if (function == 0x17) {
                    // Both ranges must be allowed; evaluate both (no short-circuit).
                    const bool readOk = checkAddress(auth.readAddress);
                    const bool writeOk = checkAddress(auth.writeAddress);
                    authorized = readOk && writeOk;
                } else {
                    authorized = checkAddress(auth.hasAddress
                        ? (auth.isWrite ? auth.writeAddress : auth.readAddress)
                        : 0);
                }
            }
        }
        if (!authorized) {
            frame.pdu[0] = static_cast<uint8_t>(function | 0x80U);
            frame.pdu[1] = 0x01;
            frame.size = 2;
            frame.response = true;
            if (!frame.broadcast && port_.send(frame)) ++stats_.responses;
            frame.size = 0;
            ++stats_.exceptions;
            ++state_.counters[2];
#if MODBUS_ENABLE_DIAGNOSTICS
            state_.addEvent(0x41);  // send event, exception 01
#endif
            continue;
        }
        const uint8_t previousDelimiter = state_.asciiDelimiter;
        const Result result = Pdu::process(frame, bank_, hooks_, &state_);
        if (result != Result::Ok && result != Result::NoResponse) {
            ++stats_.exceptions;
            ++state_.counters[2];  // bus exception error count
            if (result == Result::ServerBusy) ++state_.counters[6];
#if MODBUS_ENABLE_DIAGNOSTICS
            state_.addEvent(sendEventFor(result));
#endif
            if (errorCallback_) errorCallback_(errorContext_, result, info);
        } else if (result == Result::Ok) {
#if MODBUS_ENABLE_DIAGNOSTICS
            const uint16_t sub = (frame.size >= 3) ? readU16(frame.pdu + 1) : 0;
            const bool eventFetch = (function == 0x0B || function == 0x0C);
            const bool restart = (function == 0x08 && sub == 0x0001);
            // A clear (08/0A) resets the counter; counting the clear itself would
            // undo it (fifth external review).
            const bool clear = (function == 0x08 && sub == 0x000A);
            if (!eventFetch && !restart && !clear) ++state_.eventCount;
            if (!restart) state_.addEvent(0x40);  // normal send event
#endif
        } else {
#if MODBUS_ENABLE_DIAGNOSTICS
            state_.addEvent(0x40);  // no response / listen event
#endif
        }
        if (result == Result::NoResponse) ++state_.counters[4];  // server no response
        if (frame.size && !frame.broadcast) {
            frame.response = true;
            if (port_.send(frame)) ++stats_.responses;
        }
#if MODBUS_ENABLE_ON_WRITE
        if (result == Result::Ok && writeCallback_ && writeInfo.isWrite &&
            (function == 0x05 || function == 0x06 || function == 0x0F ||
             function == 0x10 || function == 0x16 || function == 0x17)) {
            const Area area = (function == 0x05 || function == 0x0F)
                ? Area::Coil : Area::Holding;
            writeCallback_(writeContext_, area, writeInfo.writeAddress,
                           writeInfo.writeCount);
        }
#endif
        if (state_.asciiDelimiter != previousDelimiter) {
            port_.setAsciiDelimiter(state_.asciiDelimiter);
        }
    }
}
}
