#pragma once
#include <stdint.h>
#include "../Config.h"
#include "Address.h"
namespace modbus {
/**
 * Register table made of contiguous blocks owned by the application.
 * No per-register address table is stored; RAM cost is only the Block array
 * plus the user's value arrays.  This is the D-2 API.
 */
class RegisterBank {
  public:
    struct Block {
        Area area;
        uint16_t start;
        uint16_t* values;
        uint16_t count;
    };
    RegisterBank(Block* blocks = nullptr, uint8_t capacity = 0);
    bool addBlock(Area area, uint16_t start, uint16_t* values, uint16_t count);
    bool removeBlock(Area area, uint16_t start);
    bool write(Address address, uint16_t value);
    bool write(Address address, const uint16_t* values, uint16_t count);
    bool read(Address address, uint16_t& value) const;
    bool read(Address address, uint16_t* values, uint16_t count) const;
    bool contains(Address address) const;
    uint16_t count() const;
    uint8_t blockCount() const { return used_; }
    void clear() { used_ = 0; }
  private:
    Block* findBlock(Address address);
    const Block* findBlock(Address address) const;
    Block* blocks_;
    uint8_t capacity_;
    uint8_t used_ = 0;
};

/**
 * Convenience for tests and sketches that prefer explicit values instead of
 * hand-written block arrays.  It still stores contiguous values, not one
 * address entry per register.
 */
template <uint16_t N, uint8_t B = 16>
class StaticBank : public RegisterBank {
  public:
    StaticBank() : RegisterBank(blocks_, B) {}
    bool add(Address address, uint16_t value = 0, uint16_t count = 1) {
        if (count == 0 || usedValues_ + count > N) return false;
        uint16_t* values = values_ + usedValues_;
        for (uint16_t i = 0; i < count; ++i) values[i] = value;
        if (!addBlock(address.area, address.offset, values, count)) return false;
        usedValues_ = static_cast<uint16_t>(usedValues_ + count);
        return true;
    }
  private:
    uint16_t values_[N];
    Block blocks_[B];
    uint16_t usedValues_ = 0;
};
}
