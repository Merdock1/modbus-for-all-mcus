#include "RegisterBank.h"
namespace modbus {
RegisterBank::RegisterBank(Block* blocks, uint8_t capacity)
    : blocks_(blocks), capacity_(capacity) {}
RegisterBank::Block* RegisterBank::findBlock(Address address) {
    for (uint8_t i = 0; i < used_; ++i) {
        Block& b = blocks_[i];
        if (b.area != address.area) continue;
        if (address.offset < b.start) continue;
        if (static_cast<uint32_t>(address.offset) >= static_cast<uint32_t>(b.start) + b.count) continue;
        return &b;
    }
    return nullptr;
}
const RegisterBank::Block* RegisterBank::findBlock(Address address) const {
    for (uint8_t i = 0; i < used_; ++i) {
        const Block& b = blocks_[i];
        if (b.area != address.area) continue;
        if (address.offset < b.start) continue;
        if (static_cast<uint32_t>(address.offset) >= static_cast<uint32_t>(b.start) + b.count) continue;
        return &b;
    }
    return nullptr;
}
bool RegisterBank::addBlock(Area area, uint16_t start, uint16_t* values, uint16_t count) {
    return addBlock(area, start, values, count, BlockAccess::ReadWrite);
}
bool RegisterBank::addBlock(Area area, uint16_t start, uint16_t* values, uint16_t count,
                            BlockAccess access) {
    if (!values || count == 0 || !blocks_ || used_ >= capacity_) return false;
    if (static_cast<uint32_t>(start) + count > 0x10000UL) return false;
    for (uint8_t i = 0; i < used_; ++i) {
        const Block& b = blocks_[i];
        if (b.area != area) continue;
        const uint32_t end = static_cast<uint32_t>(start) + count;
        const uint32_t bend = static_cast<uint32_t>(b.start) + b.count;
        if (start < bend && b.start < end) return false;  // overlap
    }
    blocks_[used_++] = Block{area, start, values, count, access};
    return true;
}
bool RegisterBank::removeBlock(Area area, uint16_t start) {
    for (uint8_t i = 0; i < used_; ++i) {
        if (blocks_[i].area == area && blocks_[i].start == start) {
            blocks_[i] = blocks_[used_ - 1];
            --used_;
            return true;
        }
    }
    return false;
}
bool RegisterBank::setBlockAccess(Area area, uint16_t start, BlockAccess access) {
    for (uint8_t i = 0; i < used_; ++i) {
        if (blocks_[i].area == area && blocks_[i].start == start) {
            blocks_[i].access = access;
            return true;
        }
    }
    return false;
}
BlockAccess RegisterBank::access(Address address) const {
    const Block* b = findBlock(address);
    return (b && b->access == BlockAccess::ReadOnly) ? BlockAccess::ReadOnly
                                                     : BlockAccess::ReadWrite;
}
Result RegisterBank::checkWrite(Address address, uint16_t value) const {
    const Block* b = findBlock(address);
    if (!b) return Result::IllegalAddress;
    // APP V1.1b3 §7: a read-only item is "not an allowable address" for a write
    // (02); 03 is only for a malformed request.
    if (readOnly_ || b->access == BlockAccess::ReadOnly) return Result::IllegalAddress;
    if (writeValidator_) {
        const Result result = writeValidator_(writeValidatorContext_, address.area,
                                              address.offset, value);
        if (result != Result::Ok) return result;
    }
    return Result::Ok;
}
bool RegisterBank::update(Address address, uint16_t value) {
    Block* b = findBlock(address);
    if (!b) return false;
    b->values[address.offset - b->start] = value;
    return true;
}
uint16_t* RegisterBank::pointer(Address address) {
    Block* b = findBlock(address);
    if (!b) return nullptr;
    return &b->values[address.offset - b->start];
}
bool RegisterBank::update(Address address, const uint16_t* values, uint16_t count) {
    if (!values || count == 0) return false;
    if (static_cast<uint32_t>(address.offset) + count > 0x10000UL) return false;
    for (uint16_t i = 0; i < count; ++i) {
        if (!contains(Address{address.area, static_cast<uint16_t>(address.offset + i)})) {
            return false;
        }
    }
    for (uint16_t i = 0; i < count; ++i) {
        update(Address{address.area, static_cast<uint16_t>(address.offset + i)}, values[i]);
    }
    return true;
}
bool RegisterBank::write(Address address, uint16_t value) {
    Block* b = findBlock(address);
    if (!b) return false;
    if (readOnly_ || b->access == BlockAccess::ReadOnly) return false;
    b->values[address.offset - b->start] = value;
    return true;
}
bool RegisterBank::write(Address address, const uint16_t* values, uint16_t count) {
    if (!values || count == 0) return false;
    if (static_cast<uint32_t>(address.offset) + count > 0x10000UL) return false;
    for (uint16_t i = 0; i < count; ++i) {
        const Address current{address.area, static_cast<uint16_t>(address.offset + i)};
        const Block* b = findBlock(current);
        if (!b || readOnly_ || b->access == BlockAccess::ReadOnly) return false;
    }
    for (uint16_t i = 0; i < count; ++i) {
        write(Address{address.area, static_cast<uint16_t>(address.offset + i)}, values[i]);
    }
    return true;
}
bool RegisterBank::read(Address address, uint16_t& value) const {
    const Block* b = findBlock(address);
    if (!b) return false;
    value = b->values[address.offset - b->start];
    return true;
}
bool RegisterBank::read(Address address, uint16_t* values, uint16_t count) const {
    if (!values || count == 0) return false;
    if (static_cast<uint32_t>(address.offset) + count > 0x10000UL) return false;
    for (uint16_t i = 0; i < count; ++i) {
        if (!read(Address{address.area, static_cast<uint16_t>(address.offset + i)}, values[i])) return false;
    }
    return true;
}
bool RegisterBank::contains(Address address) const { return findBlock(address) != nullptr; }
uint32_t RegisterBank::count() const {
    uint32_t total = 0;
    for (uint8_t i = 0; i < used_; ++i) total += blocks_[i].count;
    return total;
}
}
