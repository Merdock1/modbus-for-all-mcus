// Board identity — POLICY, not just a convenience.
//
// Every bench firmware MUST identify itself in two places, so a log or a
// capture always says which board a message came from:
//
//   1. Holding register 0 (HR0): 0xB0xx, where xx names the board.  A gateway,
//      an adapter or a battery reads it and knows who answered without guessing
//      from the register map.  Two boards with the same map (the ESP32-WROOM and
//      the STM32F411 both start at 0x1000) were once indistinguishable, and that
//      cost hours of chasing a "broken" gateway that was simply a different
//      board on the wrong adapter.
//
//   2. The console: every line starts with a tag such as "[F411] ", so the raw
//      serial capture is readable on its own.
//
// Rules for a new bench firmware:
//   - take the next free board id below and add it here;
//   - set hr[0] = boardId(MODBUS_BOARD_<BOARD>) after filling the map;
//   - print BOARD_TAG before every console line;
//   - the batteries must not overwrite HR0 (scripts/hw/battery_rtu_slave.py
//     leaves it alone) and report it with whois.py.
//
// The identity is additive: HR1 onwards keep the values the batteries expect.
#pragma once
#include <stdint.h>

#define MODBUS_BOARD_NANO    0x01
#define MODBUS_BOARD_WROOM   0x02
#define MODBUS_BOARD_S3      0x03
#define MODBUS_BOARD_F411    0x04
// 0x05..0x07 free for new boards.
#define MODBUS_BOARD_MAXREGS 0x08   // any board running a *_maxregs sketch

static inline uint16_t boardId(uint8_t board, bool maxregs = false) {
    return static_cast<uint16_t>(0xB000U | (maxregs ? MODBUS_BOARD_MAXREGS : board));
}
