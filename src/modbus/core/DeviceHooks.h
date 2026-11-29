#pragma once
#include <stdint.h>
#include "Result.h"
namespace modbus {
/**
 * Optional application hooks for function codes that are not backed by the
 * register bank: files, FIFO, diagnostics, server id and device identity.
 * A Server without hooks answers these codes with IllegalFunction.
 */
class DeviceHooks {
  public:
    virtual ~DeviceHooks() = default;
    virtual Result readFile(uint16_t, uint16_t, uint16_t, uint16_t*) { return Result::IllegalFunction; }
    virtual Result writeFile(uint16_t, uint16_t, uint16_t, const uint16_t*) { return Result::IllegalFunction; }
    virtual Result readFifo(uint16_t, uint16_t* values, uint16_t& count) {
        (void)values;
        count = 0;
        return Result::IllegalFunction;
    }
    virtual uint8_t exceptionStatus() { return 0; }
    virtual Result diagnostics(uint16_t, uint16_t, uint16_t&) { return Result::IllegalFunction; }
    virtual Result serverId(uint8_t* data, uint16_t& length) {
        (void)data;
        length = 0;
        return Result::IllegalFunction;
    }
    virtual const char* deviceId(uint8_t objectId) {
        (void)objectId;
        return nullptr;
    }
};
}
