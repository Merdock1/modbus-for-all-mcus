// Board identity published in holding register 0 by every bench firmware, so a
// serial adapter or a gateway can say which board answered without guessing.
//
// HR0 = 0xB0xx where the low byte identifies the board; HR1 keeps the original
// value the batteries expect (0x1000 + i on the ESP32/STM32, 0x3000 + i on the
// Nano), so the identification is additive and nothing else changes.
#pragma once
#include <stdint.h>

#define MODBUS_BOARD_NANO   0x01
#define MODBUS_BOARD_WROOM  0x02
#define MODBUS_BOARD_S3     0x03
#define MODBUS_BOARD_F411   0x04
#define MODBUS_BOARD_MAXREGS 0x08   // any board running the *_maxregs sketch

static inline uint16_t boardId(uint8_t board, bool maxregs = false) {
    return static_cast<uint16_t>(0xB000U | (maxregs ? MODBUS_BOARD_MAXREGS : board));
}
