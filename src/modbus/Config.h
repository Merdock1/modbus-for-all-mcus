#pragma once
#include <stdint.h>

// Memory and feature configuration.  Defaults keep an ATmega328P (Nano/Uno,
// 2 KB RAM) usable for the RTU server/client base; 32-bit targets get the full
// feature set.  Override any macro from the build or before including Modbus.h.
//
// Sizes (no RAM is spent until the object exists):
//   MODBUS_MAX_PENDING     outstanding client requests; entries are in RAM.
//   MODBUS_MAX_ROUTES      Gateway routes; each route is 3 bytes.
//   MODBUS_GATEWAY_PENDING Gateway requests in flight; defaults to
//                          MODBUS_MAX_PENDING so it never caps the client.
//   MODBUS_MAX_SLAVES      Aggregator slaves; each entry is a poll slot.
//   MODBUS_MAX_TCP_CLIENTS TCP slots of TcpServer; each keeps a socket.
// Feature switches: a function compiled out answers IllegalFunction, and its
// code, tables and callbacks cost nothing in RAM or flash.


// Wired TTL lines: hold the receive pin HIGH with a pull-up and drive the
// transmit pin to its idle HIGH level, instead of leaving them to the UART.
// An RS-485 transceiver does this on its own; two boards wired TTL do not, and a
// floating pin turns noise into a start bit that eats the frame header.
//
// Active by default.  It only takes effect when the sketch tells the port which
// pins it uses (RtuPort::setRxPin / setTxPin, which the board helper sketches
// do); with a transceiver leave setRxPin(-1) and setTxPin(-1) and nothing runs.
// Set to 0 to compile the handling out.
#ifndef MODBUS_HOLD_SERIAL_PINS_IDLE
  #define MODBUS_HOLD_SERIAL_PINS_IDLE 1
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

#ifndef MODBUS_GATEWAY_PENDING
  #define MODBUS_GATEWAY_PENDING MODBUS_MAX_PENDING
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

// Easy layer sizing.  Only the easy layer (ModbusEasy.h) and PollTable use it.
#ifndef MODBUS_EASY_POLLS
  #define MODBUS_EASY_POLLS 4
#endif
#ifndef MODBUS_EASY_BLOCKS
  #define MODBUS_EASY_BLOCKS 4
#endif
// A line that fails this many times in a row is polled at most every slow
// period, until it answers again.  It is never stopped completely.
#ifndef MODBUS_EASY_SLOW_AFTER
  #define MODBUS_EASY_SLOW_AFTER 3
#endif
#ifndef MODBUS_EASY_SLOW_MS
  #define MODBUS_EASY_SLOW_MS 5000
#endif

// Optional notification after a master write.  Default on everywhere; set to 0
// to remove the callback pointer, context and call site (zero RAM/flash cost).
// The AVR compiler does not warn for this switch: the owner controls the cost.
#ifndef MODBUS_ENABLE_ON_WRITE
  #define MODBUS_ENABLE_ON_WRITE 1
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
