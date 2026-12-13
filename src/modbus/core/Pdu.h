#pragma once
#include "DeviceHooks.h"
#include "Frame.h"
#include "RegisterBank.h"
#include "Result.h"
#include "ServerState.h"
namespace modbus {
/**
 * MODBUS over Serial Line V1.02, 2.1: "The broadcast requests are necessarily
 * writing commands."  Write functions only: FC05, 06, 0F, 10, 15 (write file
 * record) and 16 (mask write).  FC17 also reads, so it is not one of them.
 */
inline bool isBroadcastWrite(uint8_t function) {
    return function == 0x05 || function == 0x06 || function == 0x0F ||
           function == 0x10 || function == 0x15 || function == 0x16;
}
class Pdu {
  public:
    static Result process(Frame& frame, RegisterBank& bank, DeviceHooks* hooks = nullptr,
                          ServerState* state = nullptr);
};
}
