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
    /**
     * Obsolete two-argument form, kept so existing applications compile.  It is
     * called by the capacity-aware overload below, which discards `capacity`
     * here: the library cannot stop this hook from writing past the 249 bytes
     * available in the Frame.  Implement serverId(data, capacity, length)
     * instead; use this form only if the id is known to be short.
     */
    virtual Result serverId(uint8_t* data, uint16_t& length) {
        (void)data;
        length = 0;
        return Result::IllegalFunction;
    }
    /**
     * Server ID field of FC11 (device specific, may be several bytes).
     * `capacity` is the space available in `data`; never write past it.
     */
    virtual Result serverId(uint8_t* data, uint16_t capacity, uint16_t& length) {
        (void)capacity;
        return serverId(data, length);
    }
    /** Run Indicator Status field: 0x00 = OFF, 0xFF = ON. */
    virtual uint8_t runIndicator() { return 0xFF; }
    /** Optional Additional Data field after the run indicator. */
    virtual Result additionalData(uint8_t* data, uint16_t capacity, uint16_t& length) {
        (void)data;
        (void)capacity;
        length = 0;
        return Result::Ok;
    }
    virtual const char* deviceId(uint8_t objectId) {
        (void)objectId;
        return nullptr;
    }
    /**
     * Conformity level of the device identification objects: 0x81 basic,
     * 0x82 regular, 0x83 extended (stream + individual access).  This is a
     * property of the device, so every response must report the same value.
     * The default derives it from the objects `deviceId()` returns: 0x83 if
     * any private object 0x80-0xFF exists, else 0x82 if any of 0x03-0x06
     * exists, else 0x81.  Objects 0x00-0x02 are mandatory (APP V1.1b3, 6.21).
     */
    virtual uint8_t deviceIdConformity() {
        for (uint16_t id = 0x80; id <= 0xFF; ++id) {
            const char* value = deviceId(static_cast<uint8_t>(id));
            if (value && value[0] != '\0') return 0x83;
        }
        for (uint8_t id = 0x03; id <= 0x06; ++id) {
            const char* value = deviceId(id);
            if (value && value[0] != '\0') return 0x82;
        }
        return 0x81;
    }
};
}
