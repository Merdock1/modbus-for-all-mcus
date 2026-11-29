#pragma once
#include "DeviceHooks.h"
#include "Frame.h"
#include "RegisterBank.h"
#include "Result.h"
namespace modbus {
class Pdu {
  public:
    static Result process(Frame& frame, RegisterBank& bank, DeviceHooks* hooks = nullptr);
};
}
