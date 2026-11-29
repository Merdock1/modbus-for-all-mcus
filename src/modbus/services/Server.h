#pragma once
#include "../core/RegisterBank.h"
#include "../transport/Port.h"
namespace modbus {
class Server {
  public:
    Server(Port& port, RegisterBank& bank, uint8_t unit = 0);
    bool begin();
    void task();
    void setUnit(uint8_t unit) { unit_ = unit; }
    RegisterBank& bank() { return bank_; }
  private:
    Port& port_;
    RegisterBank& bank_;
    uint8_t unit_ = 0;
};
}
