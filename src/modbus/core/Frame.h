#pragma once
#include <stdint.h>
#include <string.h>
#include "../Config.h"
namespace modbus {
struct Frame {
    uint8_t unit = 0;
    uint16_t transactionId = 0;
    uint32_t peer = 0;
    uint8_t pdu[kMaxPdu] = {0};
    uint16_t size = 0;
    bool broadcast = false;
    bool response = false;
};
inline uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
inline void writeU16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v >> 8);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}
}
