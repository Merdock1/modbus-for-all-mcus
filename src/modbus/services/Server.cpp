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
}

Server::Server(Port& port, RegisterBank& bank, uint8_t unit, DeviceHooks* hooks)
    : port_(port), bank_(bank), unit_(unit), hooks_(hooks) {
    state_.isAscii = port_.isAsciiLine();
}
bool Server::begin() {
    if (unit_ == 0 && port_.isSerialLine()) return false;  // 0 is not a slave address
    return port_.begin();
}
void Server::task() {
    port_.task();
    const PortStats& portStats = port_.stats();
    if (portStats.rxFrames > lastRxFrames_) {
        state_.counters[0] = static_cast<uint16_t>(state_.counters[0] + (portStats.rxFrames - lastRxFrames_));
        lastRxFrames_ = portStats.rxFrames;
    }
    const uint32_t portErrors = portStats.crcErrors + portStats.framingErrors + portStats.protocolErrors;
    state_.counters[7] = static_cast<uint16_t>(portStats.overrunErrors);
    if (portErrors > lastPortErrors_) {
        state_.counters[1] = static_cast<uint16_t>(state_.counters[1] + (portErrors - lastPortErrors_));
#if MODBUS_ENABLE_DIAGNOSTICS
        state_.addEvent(0x82);  // receive event + communication error
#endif
        lastPortErrors_ = portErrors;
    }
    while (port_.receive(frame_)) {
        const bool directTcpAnyUnit = !port_.isSerialLine() && frame_.unit == 0xFF;
        if (unit_ != 0 && frame_.unit != unit_ && !frame_.broadcast && !directTcpAnyUnit) {
            ++stats_.ignored;
            continue;
        }
        if (frame_.size == 0) {
            ++stats_.ignored;
            continue;
        }
        ++stats_.requests;
#if MODBUS_ENABLE_DIAGNOSTICS
        uint8_t receiveEvent = 0x80;
        if (frame_.broadcast) receiveEvent |= 0x40;
        if (state_.listenOnly) receiveEvent |= 0x20;
        state_.addEvent(receiveEvent);
#endif
        if (!portStats.rxFrames) ++state_.counters[0];  // fallback for fake ports
        ++state_.messageCount;
        ++state_.counters[3];  // messages addressed to this server
        const uint8_t function = frame_.pdu[0];
        if (state_.listenOnly) {
            const uint16_t sub = (frame_.size >= 3) ? readU16(frame_.pdu + 1) : 0xFFFF;
            if (function != 0x08 || sub != 0x0001) {
                ++stats_.ignored;
                continue;
            }
            const uint8_t previousDelimiter = state_.asciiDelimiter;
            Pdu::process(frame_, bank_, hooks_, &state_);
            frame_.size = 0;  // restart is processed without a response in listen-only
            if (state_.asciiDelimiter != previousDelimiter) port_.setAsciiDelimiter(state_.asciiDelimiter);
            continue;
        }
        RequestInfo info;
        info.unit = frame_.unit;
        info.function = function;
        if (frame_.size >= 3) info.address = readU16(frame_.pdu + 1);
        if (authorizeCallback_ &&
            !authorizeCallback_(authorizeContext_, frame_.peer, function, info.address)) {
            frame_.pdu[0] = static_cast<uint8_t>(function | 0x80U);
            frame_.pdu[1] = 0x01;
            frame_.size = 2;
            frame_.response = true;
            if (!frame_.broadcast && port_.send(frame_)) ++stats_.responses;
            frame_.size = 0;
            ++stats_.exceptions;
            ++state_.counters[2];
#if MODBUS_ENABLE_DIAGNOSTICS
            state_.addEvent(0x41);  // send event, exception 01
#endif
            continue;
        }
        const uint8_t previousDelimiter = state_.asciiDelimiter;
        const Result result = Pdu::process(frame_, bank_, hooks_, &state_);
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
            const uint16_t sub = (frame_.size >= 3) ? readU16(frame_.pdu + 1) : 0;
            const bool eventFetch = (function == 0x0B || function == 0x0C);
            const bool restart = (function == 0x08 && sub == 0x0001);
            if (!eventFetch && !restart) ++state_.eventCount;
            if (!restart) state_.addEvent(0x40);  // normal send event
#endif
        } else {
#if MODBUS_ENABLE_DIAGNOSTICS
            state_.addEvent(0x40);  // no response / listen event
#endif
        }
        if (result == Result::NoResponse) ++state_.counters[4];  // server no response
        if (frame_.size && !frame_.broadcast) {
            frame_.response = true;
            if (port_.send(frame_)) ++stats_.responses;
        }
        if (state_.asciiDelimiter != previousDelimiter) {
            port_.setAsciiDelimiter(state_.asciiDelimiter);
        }
    }
}
}
