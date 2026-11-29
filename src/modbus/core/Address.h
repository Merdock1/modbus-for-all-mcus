#pragma once
#include <stdint.h>
namespace modbus {
enum class Area : uint8_t { Coil, DiscreteInput, Holding, Input };
struct Address {
    Area area;
    uint16_t offset;
    bool operator==(const Address& other) const {
        return area == other.area && offset == other.offset;
    }
};
constexpr Address coil(uint16_t offset) { return Address{Area::Coil, offset}; }
constexpr Address discrete(uint16_t offset) { return Address{Area::DiscreteInput, offset}; }
constexpr Address holding(uint16_t offset) { return Address{Area::Holding, offset}; }
constexpr Address input(uint16_t offset) { return Address{Area::Input, offset}; }
}
