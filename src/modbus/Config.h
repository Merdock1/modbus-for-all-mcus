#pragma once
#include <stdint.h>

// Memory and feature configuration.  Defaults keep an ATmega328P (Nano/Uno,
// 2 KB RAM) usable for the RTU server/client base; 32-bit targets get the full
// feature set.  Override any macro from the build or before including Modbus.h.

#ifndef MODBUS_MAX_REGISTERS
  #if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
    #define MODBUS_MAX_REGISTERS 32
  #elif defined(__AVR__)
    #define MODBUS_MAX_REGISTERS 64
  #else
    #define MODBUS_MAX_REGISTERS 128
  #endif
#endif

#ifndef MODBUS_MAX_PENDING
  #if defined(__AVR__)
    #define MODBUS_MAX_PENDING 2
  #else
    #define MODBUS_MAX_PENDING 8
  #endif
#endif

#ifndef MODBUS_MAX_ROUTES
  #define MODBUS_MAX_ROUTES 4
#endif

#ifndef MODBUS_MAX_SLAVES
  #define MODBUS_MAX_SLAVES 4
#endif

#ifndef MODBUS_MAX_TCP_CLIENTS
  #define MODBUS_MAX_TCP_CLIENTS 4
#endif

// Optional function-code groups.  Disable them on small AVRs to keep the
// stack/ROM budget; the server answers IllegalFunction when compiled out.
#ifndef MODBUS_ENABLE_FILE_RECORDS
  #if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
    #define MODBUS_ENABLE_FILE_RECORDS 0
  #else
    #define MODBUS_ENABLE_FILE_RECORDS 1
  #endif
#endif

#ifndef MODBUS_ENABLE_DEVICE_ID
  #if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
    #define MODBUS_ENABLE_DEVICE_ID 0
  #else
    #define MODBUS_ENABLE_DEVICE_ID 1
  #endif
#endif

#ifndef MODBUS_ENABLE_DIAGNOSTICS
  #if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
    #define MODBUS_ENABLE_DIAGNOSTICS 0
  #else
    #define MODBUS_ENABLE_DIAGNOSTICS 1
  #endif
#endif

#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
  #if MODBUS_ENABLE_FILE_RECORDS
    #warning "MODBUS_ENABLE_FILE_RECORDS consumes AVR stack/RAM; keep it disabled on 2 KB boards"
  #endif
  #if MODBUS_ENABLE_DEVICE_ID
    #warning "MODBUS_ENABLE_DEVICE_ID adds flash/RAM; keep it disabled by default on 2 KB boards"
  #endif
  #if MODBUS_ENABLE_DIAGNOSTICS
    #warning "MODBUS_ENABLE_DIAGNOSTICS adds flash/RAM; keep it disabled by default on 2 KB boards"
  #endif
  #if MODBUS_MAX_REGISTERS > 32
    #warning "MODBUS_MAX_REGISTERS > 32 leaves little RAM for the sketch on ATmega328P"
  #endif
#endif

namespace modbus {
constexpr uint16_t kMaxPdu = 253;
constexpr uint16_t kMaxRtuAdu = 256;
constexpr uint16_t kMaxTcpAdu = 260;
constexpr uint16_t kMaxFrame = kMaxTcpAdu;
constexpr uint8_t kAnyUnit = 0;
constexpr uint8_t kBroadcastUnit = 0;
constexpr uint8_t kMaxTcpClients = MODBUS_MAX_TCP_CLIENTS;
constexpr uint8_t kGatewayQueue = 4;


constexpr uint16_t kMaxReadWords = 125;
constexpr uint16_t kMaxReadBits = 2000;
constexpr uint16_t kMaxWriteWords = 123;
constexpr uint16_t kMaxWriteBits = 1968;
constexpr uint16_t kMaxFc17WriteWords = 121;
constexpr uint16_t kMaxFileRecordReadWords = 124;
constexpr uint16_t kMaxFileRecordWriteWords = 122;
constexpr uint16_t kMaxFc15Bytes = 251;
}
