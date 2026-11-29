#include "Server.h"
#include "../core/Pdu.h"
namespace modbus {
Server::Server(Port& port, RegisterBank& bank, uint8_t unit, DeviceHooks* hooks)
    : port_(port), bank_(bank), unit_(unit), hooks_(hooks) {}
bool Server::begin() { return port_.begin(); }
void Server::task() {
    port_.task();
    Frame frame;
    while (port_.receive(frame)) {
        if (unit_ != 0 && frame.unit != unit_ && !frame.broadcast) {
            ++stats_.ignored;
            continue;
        }
        if (frame.size == 0) {
            ++stats_.ignored;
            continue;
        }
        ++stats_.requests;
        Frame requestCopy;
        if (errorCallback_) requestCopy = frame;
        const Result result = Pdu::process(frame, bank_, hooks_);
        if (result != Result::Ok && result != Result::NoResponse) {
            ++stats_.exceptions;
            if (errorCallback_) errorCallback_(errorContext_, result, requestCopy);
        }
        if (frame.size && !frame.broadcast) {
            frame.response = true;
            if (port_.send(frame)) ++stats_.responses;
        }
    }
}
}
