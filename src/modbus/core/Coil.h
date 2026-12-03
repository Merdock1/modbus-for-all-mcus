#pragma once
#include <stdint.h>
namespace modbus {
/**
 * A coil (or discrete input) of the sketch's own uint16_t array, used as a
 * bool.  It binds to its element when declared, so it can never be left
 * unbound, and it costs one pointer: 2 B on AVR per Coil.
 *
 *   uint16_t coilValues[2];
 *   modbus::Coil led(coilValues[0]);
 *   led = true;                        // stores 1
 *   if (alarm) digitalWrite(LED, HIGH);
 *
 * Holding registers need no wrapper: use a reference,
 * `uint16_t& setpoint = holdingValues[1];`, which costs nothing.
 *
 * Only sketch arrays work here; a storage the bank owns is reached with
 * RegisterBank::pointer(), which also lets a reference or a Coil bind to it.
 */
class Coil {
  public:
    explicit constexpr Coil(uint16_t& storage) : raw_(storage) {}
    /** Non-zero storage reads as true. */
    operator bool() const { return raw_ != 0; }
    /** Stores exactly 1 or 0, matching what the server writes. */
    Coil& operator=(bool value) {
        raw_ = value ? 1 : 0;
        return *this;
    }
    /**
     * Copy assignment is declared explicitly: the implicit one is deleted for
     * a class with a reference member, so `alarm = led;` would not compile.
     */
    Coil& operator=(const Coil& other) {
        raw_ = other.raw_ != 0 ? 1 : 0;
        return *this;
    }
  private:
    uint16_t& raw_;
};
}
