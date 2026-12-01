#include "Server.h"
#include "../core/Pdu.h"
namespace modbus {
Server::Server(Port& port, RegisterBank& bank, uint8_t unit, DeviceHooks* hooks)
    : port_(port), bank_(bank), unit_(unit), hooks_(hooks) {
    state_.isAscii = port_.isAsciiLine();
}
bool Server::begin() { return port_.begin(); }
void Server::task() {
    port_.task();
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
        ++state_.counters[0];  // bus message count
        ++state_.messageCount;
        if (unit_ != 0) ++state_.counters[3];  // server message count
        const uint8_t function = frame_.pdu[0];
        if (state_.listenOnly && function != 0x08) {
            ++stats_.ignored;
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
            if (port_.send(frame_)) ++stats_.responses;
            ++stats_.exceptions;
            ++state_.counters[2];
            ++state_.eventCount;
            state_.addEvent(0x01);
            continue;
        }
        const uint8_t previousDelimiter = state_.asciiDelimiter;
        const Result result = Pdu::process(frame_, bank_, hooks_, &state_);
        if (result != Result::Ok && result != Result::NoResponse) {
            ++stats_.exceptions;
            ++state_.counters[2];  // bus exception error count
            ++state_.eventCount;
            state_.addEvent(0x01);
            if (errorCallback_) errorCallback_(errorContext_, result, info);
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
