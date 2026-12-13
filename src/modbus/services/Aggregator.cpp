#include "Aggregator.h"
namespace modbus {
Aggregator::Aggregator(Server& local, Clock clock) : local_(local), clock_(clock) {}
bool Aggregator::begin() {
    if (!local_.begin()) return false;
    for (uint8_t i = 0; i < MODBUS_MAX_SLAVES; ++i) {
        if (slaves_[i].used && !slaves_[i].client->begin()) return false;
    }
    return true;
}
bool Aggregator::addHolding(Client& client, uint8_t unit, uint16_t from, uint16_t to,
                            uint16_t count, uint32_t intervalMs) {
    return add(Area::Holding, client, unit, from, to, count, intervalMs);
}
bool Aggregator::addInput(Client& client, uint8_t unit, uint16_t from, uint16_t to,
                          uint16_t count, uint32_t intervalMs) {
    return add(Area::Input, client, unit, from, to, count, intervalMs);
}
bool Aggregator::add(Area area, Client& client, uint8_t unit, uint16_t from, uint16_t to,
                     uint16_t count, uint32_t intervalMs) {
    if (count < 1 || count > kMaxReadWords || intervalMs == 0) return false;
    // Both blocks must fit in the 16-bit register space.  Without this check
    // to + count wraps around and the "is it mapped?" loop inspects 0.. instead
    // of the real block, while every later poll fails silently.
    if (static_cast<uint32_t>(to) + count > 0x10000UL) return false;
    if (static_cast<uint32_t>(from) + count > 0x10000UL) return false;
    for (uint8_t i = 0; i < MODBUS_MAX_SLAVES; ++i) {
        if (!slaves_[i].used) {
            Slave& slave = slaves_[i];
            slave.used = true;
            slave.owner = this;
            slave.area = area;
            slave.client = &client;
            slave.unit = unit;
            slave.from = from;
            slave.to = to;
            slave.count = count;
            slave.interval = intervalMs;
            slave.next = clock_ ? static_cast<uint32_t>(clock_()) : 0;
            for (uint16_t j = 0; j < count; ++j) {
                if (!local_.bank().contains(Address{area, static_cast<uint16_t>(to + j)})) {
                    slave.used = false;
                    return false;
                }
            }
            return true;
        }
    }
    return false;
}
void Aggregator::onRead(void* raw, Result result, const Frame&) {
    Slave* slave = static_cast<Slave*>(raw);
    if (!slave || !slave->used) return;
    if (result == Result::Ok && slave->owner) {
        // The Client decoded the values into slave->values before the callback.
        // update() bypasses ReadOnly so a published map can stay read-only for
        // remote masters while the aggregator owns its refresh.
        if (!slave->owner->local_.bank().update(Address{slave->area, slave->to},
                                                slave->values, slave->count)) {
            slave->pending = false;
            return;
        }
    }
    slave->pending = false;
}
void Aggregator::task() {
    local_.task();
    for (uint8_t i = 0; i < MODBUS_MAX_SLAVES; ++i) {
        if (!slaves_[i].used) continue;
        slaves_[i].client->task();
    }
    const uint32_t now = clock_ ? static_cast<uint32_t>(clock_()) : 0;
    for (uint8_t i = 0; i < MODBUS_MAX_SLAVES; ++i) {
        Slave& slave = slaves_[i];
        if (!slave.used || slave.pending) continue;
        if (static_cast<int32_t>(now - slave.next) < 0) continue;
        const bool sent = slave.area == Area::Input
            ? slave.client->readInputRegisters(slave.unit, slave.from, slave.count,
                                               slave.values, &Aggregator::onRead, &slave)
            : slave.client->readHolding(slave.unit, slave.from, slave.count, slave.values,
                                        &Aggregator::onRead, &slave);
        if (!sent) {
            slave.next = now + slave.interval;
            continue;
        }
        slave.pending = true;
        slave.next = now + slave.interval;
    }
}
}
