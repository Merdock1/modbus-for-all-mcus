#pragma once
#include <stdint.h>

// RAMEND and RAMSTART come from here, and the size decision below reads them.  Without
// this include the answer depended on whether <avr/io.h> had already been pulled in by
// something else: a translation unit that included Config.h first fell into the
// "AVR without RAMEND, assume small" branch and compiled different feature switches
// than the rest of the program.  On Mega-class parts that means two views of the same
// struct with different sizes.
#if defined(__AVR__)
  #include <avr/io.h>
#endif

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

// Small-RAM boards: ask the toolchain how much RAM there is instead of naming
// chips.  An ATmega328P, an ATmega168 and a clone such as the LGT8F328P all have
// 2 KB or less, and only the first of those three defines __AVR_ATmega328P__, so a
// name test silently skipped the clones: MODBUS_ENABLE_FILE_RECORDS stayed on in a
// board that cannot afford it.  Non-AVR targets keep the full feature set.
#if defined(__AVR__) && defined(RAMEND) && defined(RAMSTART)
  #define MODBUS_SMALL_RAM ((RAMEND - RAMSTART) <= 2048)
#elif defined(__AVR__)
  #define MODBUS_SMALL_RAM 1   /* AVR without RAMEND: assume the small budget */
#else
  #define MODBUS_SMALL_RAM 0
#endif

// Optional function-code groups.  Disable them on small AVRs to keep the
// stack/ROM budget; the server answers IllegalFunction when compiled out.
#ifndef MODBUS_ENABLE_FILE_RECORDS
  #if MODBUS_SMALL_RAM
    #define MODBUS_ENABLE_FILE_RECORDS 0
  #else
    #define MODBUS_ENABLE_FILE_RECORDS 1
  #endif
#endif

#ifndef MODBUS_ENABLE_DEVICE_ID
  #if MODBUS_SMALL_RAM
    #define MODBUS_ENABLE_DEVICE_ID 0
  #else
    #define MODBUS_ENABLE_DEVICE_ID 1
  #endif
#endif

#ifndef MODBUS_ENABLE_DIAGNOSTICS
  #if MODBUS_SMALL_RAM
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

// Background RTU transmission (off by default).  With 1, RtuPort::send() hands
// the frame to the UART buffer and returns; task() releases the driver-enable
// pin once the last character has left (see docs/PROTOCOL.md).  Only on a port
// whose UART reports free transmit space (availableForWrite()) and only when
// the whole frame fits in it; otherwise send() blocks as with 0.  With 0 the
// code and RAM are exactly those of the blocking port.
#ifndef MODBUS_RTU_BACKGROUND_TX
  #define MODBUS_RTU_BACKGROUND_TX 0
#endif

#if MODBUS_SMALL_RAM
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

// The switches above decide what the compiled library is, and three of them change
// the size of modbus::Server or modbus::RtuPort.  They only work as build options that reach every file
// (build_flags, --build-property): a #define written in the sketch reaches the sketch
// and not the library, and the two then disagree about the same class.  MODBUS_ABI
// turns that disagreement into a link error instead of a silent one: Server lives in an
// inline namespace named after the switches, so a sketch built with other values asks
// the linker for a Server the library does not have, e.g.
//   undefined reference to `modbus::cfg_fr0_id0_dg1_ow1_bt0_mp2_ep4_mr4_ms4_gp2::Server::Server(...)'
// Read the name as: file records, device id, diagnostics, on-write, background RTU
// transmission (which changes the size of modbus::RtuPort).  It is a name only: no
// RAM, no flash.
// The sizes that set the layout of Client, PollTable, Gateway and Aggregator are part of
// the name too (pending requests, poll lines, routes, aggregated slaves, gateway contexts): their arrays live
// in the headers and their loops in the library, so a different value in the sketch would
// silently disagree as well.
#define MODBUS_ABI_JOIN_(fr, id, dg, ow, bt, mp, ep, mr, ms, gp) \
    cfg_fr##fr##_id##id##_dg##dg##_ow##ow##_bt##bt##_mp##mp##_ep##ep##_mr##mr##_ms##ms##_gp##gp
#define MODBUS_ABI_JOIN(fr, id, dg, ow, bt, mp, ep, mr, ms, gp) \
    MODBUS_ABI_JOIN_(fr, id, dg, ow, bt, mp, ep, mr, ms, gp)
#define MODBUS_ABI MODBUS_ABI_JOIN(MODBUS_ENABLE_FILE_RECORDS, MODBUS_ENABLE_DEVICE_ID, \
                                   MODBUS_ENABLE_DIAGNOSTICS, MODBUS_ENABLE_ON_WRITE, \
                                   MODBUS_RTU_BACKGROUND_TX, MODBUS_MAX_PENDING, \
                                   MODBUS_EASY_POLLS, MODBUS_MAX_ROUTES, MODBUS_MAX_SLAVES, \
                                   MODBUS_GATEWAY_PENDING)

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
