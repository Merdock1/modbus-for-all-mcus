#pragma once
#include <stdint.h>
#ifndef MODBUS_MAX_REGISTERS
  #define MODBUS_MAX_REGISTERS 128
#endif
#ifndef MODBUS_MAX_PENDING
  #define MODBUS_MAX_PENDING 8
#endif
#ifndef MODBUS_MAX_ROUTES
  #define MODBUS_MAX_ROUTES 4
#endif
#ifndef MODBUS_MAX_SLAVES
  #define MODBUS_MAX_SLAVES 4
#endif
namespace modbus {
constexpr uint16_t kMaxPdu = 253;
constexpr uint16_t kMaxFrame = 260;
constexpr uint8_t kMaxTcpClients = 4;
constexpr uint16_t kMaxReadWords = 125;
constexpr uint16_t kMaxReadBits = 2000;
constexpr uint16_t kMaxWriteWords = 123;
constexpr uint16_t kMaxWriteBits = 1968;
}
