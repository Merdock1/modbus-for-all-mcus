// PROTOTYPE written by the auditor to measure the cost of an "easy" layer.
// Not part of the library.  Thin wrappers over the existing classes.
// v2: adds a polling table (idea taken from SimpleModbusNG's packet list;
// no code was copied, that project is GPL-3.0 and this library is BSD-3-Clause).
#pragma once
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#ifndef MODBUS_EASY_BLOCKS
  #define MODBUS_EASY_BLOCKS 4
#endif

/** RTU slave in one object: owns the bank, the port and the server. */
class ModbusRtuSlave {
  public:
    /** dePin = -1 for auto-direction RS-485 modules. */
    ModbusRtuSlave(HardwareSerial& serial, uint8_t id, int16_t dePin = -1)
        : bank_(blocks_, MODBUS_EASY_BLOCKS), port_(serial, dePin), server_(port_, bank_, id) {}
    bool holding(uint16_t first, uint16_t* values, uint16_t count)  { return bank_.addBlock(modbus::Area::Holding, first, values, count); }
    bool coils(uint16_t first, uint16_t* values, uint16_t count)    { return bank_.addBlock(modbus::Area::Coil, first, values, count); }
    bool inputs(uint16_t first, uint16_t* values, uint16_t count)   { return bank_.addBlock(modbus::Area::Input, first, values, count, modbus::BlockAccess::ReadOnly); }
    bool discretes(uint16_t first, uint16_t* values, uint16_t count){ return bank_.addBlock(modbus::Area::DiscreteInput, first, values, count, modbus::BlockAccess::ReadOnly); }
    /** Opens the UART (8E1 by default) and starts answering. */
    bool begin(uint32_t baud = 9600, uint8_t config = SERIAL_8E1) { return server_.begin(baud, config); }
    void task() { server_.task(); }
    modbus::Server& server() { return server_; }   // full API when needed
    modbus::RegisterBank& bank() { return bank_; }
  private:
    modbus::RegisterBank::Block blocks_[MODBUS_EASY_BLOCKS];
    modbus::RegisterBank bank_;
    modbus::RtuPort port_;
    modbus::Server server_;
};

/** RTU master whose calls wait for the answer and return the result. */
class ModbusRtuMaster {
  public:
    ModbusRtuMaster(HardwareSerial& serial, int16_t dePin = -1, uint32_t timeoutMs = 1000)
        : port_(serial, dePin), client_(port_, millis, timeoutMs) {}
    bool begin(uint32_t baud = 9600, uint8_t config = SERIAL_8E1) { return client_.begin(baud, config); }
    modbus::Result readHolding(uint8_t id, uint16_t address, uint16_t count, uint16_t* values) {
        return wait(client_.readHolding(id, address, count, values, &done, this));
    }
    modbus::Result readInputs(uint8_t id, uint16_t address, uint16_t count, uint16_t* values) {
        return wait(client_.readInputRegisters(id, address, count, values, &done, this));
    }
    modbus::Result readCoils(uint8_t id, uint16_t address, uint16_t count, bool* values) {
        return wait(client_.readCoils(id, address, count, values, &done, this));
    }
    modbus::Result writeHolding(uint8_t id, uint16_t address, uint16_t value) {
        return wait(client_.writeSingle(id, address, value, &done, this));
    }
    modbus::Result writeCoil(uint8_t id, uint16_t address, bool value) {
        return wait(client_.writeCoil(id, address, value, &done, this));
    }
    modbus::Client& client() { return client_; }   // asynchronous API when needed
  private:
    static void done(void* self, modbus::Result result, const modbus::Frame&) {
        ModbusRtuMaster* m = static_cast<ModbusRtuMaster*>(self);
        m->result_ = result; m->finished_ = true;
    }
    modbus::Result wait(bool started) {
        if (!started) return client_.lastError();
        finished_ = false;   // note: a broadcast completes inside the call
        // (prototype: the real version must set finished_ before the call)
        while (!finished_) { client_.task(); yield(); }
        return result_;
    }
    modbus::RtuPort port_;
    modbus::Client client_;
    volatile bool finished_ = false;
    modbus::Result result_ = modbus::Result::Ok;
};

#ifndef MODBUS_EASY_POLLS
  #define MODBUS_EASY_POLLS 4
#endif

/**
 * RTU master driven by a table: describe once what to read or write and how
 * often; task() does the rest without blocking.  Each entry keeps its own
 * status, so the sketch knows which data is fresh.
 */
class ModbusRtuPoller {
  public:
    ModbusRtuPoller(HardwareSerial& serial, int16_t dePin = -1, uint32_t timeoutMs = 1000)
        : port_(serial, dePin), client_(port_, millis, timeoutMs) {}
    bool begin(uint32_t baud = 9600, uint8_t config = SERIAL_8E1) { return client_.begin(baud, config); }
    /** Read `count` holding registers of slave `id` into `values` every `everyMs`. Returns the entry index or -1. */
    int8_t read(uint8_t id, uint16_t address, uint16_t count, uint16_t* values, uint16_t everyMs) { return add(false, id, address, count, values, everyMs); }
    /** Write `count` holding registers of slave `id` from `values` every `everyMs`. */
    int8_t write(uint8_t id, uint16_t address, uint16_t count, uint16_t* values, uint16_t everyMs) { return add(true, id, address, count, values, everyMs); }
    void task() {
        client_.task();
        if (busy_) return;
        const uint32_t now = millis();
        for (uint8_t n = 0; n < used_; ++n) {
            const uint8_t i = static_cast<uint8_t>((next_ + n) % used_);
            Entry& e = entries_[i];
            if (static_cast<int32_t>(now - e.due) < 0) continue;
            current_ = i;
            const bool started = e.isWrite
                ? client_.writeHolding(e.id, e.address, e.values, e.count, &done, this)
                : client_.readHolding(e.id, e.address, e.count, e.values, &done, this);
            e.due = now + e.everyMs;
            if (started) busy_ = true; else fail(e);
            next_ = static_cast<uint8_t>(i + 1);
            return;
        }
    }
    /** True when the last exchange of this entry succeeded. */
    bool ok(int8_t entry) const { return entry >= 0 && entry < used_ && entries_[entry].fails == 0 && entries_[entry].done; }
    /** Consecutive failures of this entry (0 = healthy). */
    uint8_t fails(int8_t entry) const { return (entry >= 0 && entry < used_) ? entries_[entry].fails : 255; }
    modbus::Result lastResult(int8_t entry) const { return (entry >= 0 && entry < used_) ? entries_[entry].last : modbus::Result::InvalidArgument; }
    modbus::Client& client() { return client_; }
  private:
    struct Entry {
        uint16_t* values; uint32_t due; uint16_t address; uint16_t count; uint16_t everyMs;
        uint8_t id; uint8_t fails; modbus::Result last; bool isWrite; bool done;
    };
    int8_t add(bool isWrite, uint8_t id, uint16_t address, uint16_t count, uint16_t* values, uint16_t everyMs) {
        if (used_ >= MODBUS_EASY_POLLS || !values || count == 0) return -1;
        Entry& e = entries_[used_];
        e.values = values; e.due = 0; e.address = address; e.count = count; e.everyMs = everyMs;
        e.id = id; e.fails = 0; e.last = modbus::Result::Ok; e.isWrite = isWrite; e.done = false;
        return static_cast<int8_t>(used_++);
    }
    static void fail(Entry& e) { if (e.fails < 255) ++e.fails; }
    static void done(void* self, modbus::Result result, const modbus::Frame&) {
        ModbusRtuPoller* p = static_cast<ModbusRtuPoller*>(self);
        Entry& e = p->entries_[p->current_];
        e.last = result; e.done = true;
        if (result == modbus::Result::Ok) e.fails = 0; else fail(e);
        p->busy_ = false;
    }
    modbus::RtuPort port_;
    modbus::Client client_;
    Entry entries_[MODBUS_EASY_POLLS];
    uint8_t used_ = 0, next_ = 0, current_ = 0;
    bool busy_ = false;
};
