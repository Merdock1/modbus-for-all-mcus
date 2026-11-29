#pragma once
#include <stdint.h>
#include "../Config.h"
#include "Address.h"
namespace modbus {
class RegisterBank {
  public:
    bool add(Address address, uint16_t value = 0, uint16_t count = 1);
    bool remove(Address address, uint16_t count = 1);
    bool write(Address address, uint16_t value);
    bool write(Address address, const uint16_t* values, uint16_t count);
    bool read(Address address, uint16_t& value) const;
    bool read(Address address, uint16_t* values, uint16_t count) const;
    bool contains(Address address) const;
    uint16_t count() const { return count_; }
    void clear() { count_ = 0; }
  private:
    struct Entry { Address address; uint16_t value; };
    int16_t find(Address address) const;
    Entry entries_[MODBUS_MAX_REGISTERS];
    uint16_t count_ = 0;
};
}
