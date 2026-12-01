#pragma once
#include "../Config.h"
#include <stdint.h>
#include <string.h>
namespace modbus {
/**
 * Runtime state owned by Server: listen-only mode and the eight serial-line
 * counters from SL appendix A (FC08 sub-functions 0x0B..0x12).
 */
struct ServerState {
    bool listenOnly = false;
    bool isAscii = false;
    uint8_t exceptionStatus = 0;
    uint8_t asciiDelimiter = ':';
    uint16_t counters[8] = {0};  // 0B..12
    uint16_t diagnosticRegister = 0;
    uint16_t eventCount = 0;
    uint16_t messageCount = 0;
#if MODBUS_ENABLE_DIAGNOSTICS
    uint8_t eventLog[64] = {0};
    uint8_t eventLogLength = 0;

    // Newest event first, as required by APP §6.10.
    void addEvent(uint8_t value) {
        if (eventLogLength < sizeof(eventLog)) {
            memmove(eventLog + 1, eventLog, eventLogLength);
            ++eventLogLength;
        } else {
            memmove(eventLog + 1, eventLog, sizeof(eventLog) - 1);
        }
        eventLog[0] = value;
    }
#endif
};
}
