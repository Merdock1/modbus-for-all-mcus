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
        if (unit_ != 0 && frame.unit != unit_ && !frame.broadcast) continue;
        if (frame.size == 0) continue;
        Pdu::process(frame, bank_, hooks_);
        if (frame.size && !frame.broadcast) {
            frame.response = true;
            port_.send(frame);
        }
    }
}
}
