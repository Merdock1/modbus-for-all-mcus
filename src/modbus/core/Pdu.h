#pragma once
#include "Frame.h"
#include "RegisterBank.h"
#include "Result.h"
namespace modbus {
class Pdu {
  public:
    static Result process(Frame& frame, RegisterBank& bank);
};
}
