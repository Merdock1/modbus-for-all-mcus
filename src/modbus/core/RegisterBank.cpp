#include "RegisterBank.h"
namespace modbus {
int16_t RegisterBank::find(Address address) const {
    for (uint16_t i = 0; i < count_; ++i) {
        if (entries_[i].address == address) return static_cast<int16_t>(i);
    }
    return -1;
}
bool RegisterBank::add(Address address, uint16_t value, uint16_t count) {
    if (count == 0 || static_cast<uint32_t>(address.offset) + count > 0x10000UL) return false;
    for (uint16_t i = 0; i < count; ++i) {
        Address current{address.area, static_cast<uint16_t>(address.offset + i)};
        if (!contains(current)) {
            if (count_ >= MODBUS_MAX_REGISTERS) return false;
            entries_[count_++] = Entry{current, value};
        }
    }
    return true;
}
bool RegisterBank::remove(Address address, uint16_t count) {
    if (count == 0) return false;
    bool any = false;
    for (uint16_t i = 0; i < count; ++i) {
        Address current{address.area, static_cast<uint16_t>(address.offset + i)};
        int16_t at = find(current);
        if (at < 0) continue;
        entries_[at] = entries_[count_ - 1];
        --count_;
        any = true;
    }
    return any;
}
bool RegisterBank::write(Address address, uint16_t value) {
    int16_t at = find(address);
    if (at < 0) return false;
    entries_[at].value = value;
    return true;
}
bool RegisterBank::write(Address address, const uint16_t* values, uint16_t count) {
    if (!values || count == 0) return false;
    for (uint16_t i = 0; i < count; ++i) {
        if (!contains(Address{address.area, static_cast<uint16_t>(address.offset + i)})) return false;
    }
    for (uint16_t i = 0; i < count; ++i) {
        write(Address{address.area, static_cast<uint16_t>(address.offset + i)}, values[i]);
    }
    return true;
}
bool RegisterBank::read(Address address, uint16_t& value) const {
    int16_t at = find(address);
    if (at < 0) return false;
    value = entries_[at].value;
    return true;
}
bool RegisterBank::read(Address address, uint16_t* values, uint16_t count) const {
    if (!values || count == 0) return false;
    for (uint16_t i = 0; i < count; ++i) {
        if (!read(Address{address.area, static_cast<uint16_t>(address.offset + i)}, values[i])) return false;
    }
    return true;
}
bool RegisterBank::contains(Address address) const { return find(address) >= 0; }
}
