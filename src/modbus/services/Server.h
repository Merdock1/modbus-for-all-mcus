#pragma once
#include "../core/DeviceHooks.h"
#include "../core/RegisterBank.h"
#include "../transport/Port.h"
namespace modbus {
class Server {
  public:
    Server(Port& port, RegisterBank& bank, uint8_t unit = 0, DeviceHooks* hooks = nullptr);
    bool begin();
    void task();
    void setUnit(uint8_t unit) { unit_ = unit; }
    void setHooks(DeviceHooks* hooks) { hooks_ = hooks; }
    RegisterBank& bank() { return bank_; }
  private:
    Port& port_;
    RegisterBank& bank_;
    uint8_t unit_ = 0;
    DeviceHooks* hooks_ = nullptr;
};
}
