#include "PollTable.h"
namespace modbus {
PollTable::PollTable(Client& client, Clock clock) : client_(client), clock_(clock) {}
uint32_t PollTable::now() const {
    return clock_ ? static_cast<uint32_t>(clock_()) : 0;
}

int8_t PollTable::add(Op op, uint8_t id, uint16_t address, uint16_t count,
                      void* values, uint16_t everyMs) {
    if (used_ >= MODBUS_EASY_POLLS || values == nullptr || count == 0) return -1;
    const bool isWrite = (op == Op::WriteHolding || op == Op::WriteCoils);
    // A unit 0 line is a broadcast: writes only, never answered.
    if (id == 0 && !isWrite) return -1;
    // Protocol limits per operation.  A count above them can never be served
    // and, for a broadcast, would overrun the 253-byte PDU built in
    // startBroadcast().  Reject it here, where the sketch can see the error.
    uint16_t maxCount = 0;
    switch (op) {
        case Op::ReadHolding:
        case Op::ReadInputs: maxCount = kMaxReadWords; break;
        case Op::ReadCoils:
        case Op::ReadDiscretes: maxCount = kMaxReadBits; break;
        case Op::WriteHolding: maxCount = kMaxWriteWords; break;
        case Op::WriteCoils: maxCount = kMaxWriteBits; break;
    }
    if (count > maxCount) return -1;
    // The last register of the block must exist: address + count <= 0x10000.
    if (static_cast<uint32_t>(address) + count > 0x10000UL) return -1;
    Line& line = lines_[used_];
    line.due = now();          // due at once, also right after the clock wraps
    line.values = values;
    line.everyMs = everyMs;
    line.address = address;
    line.count = count;
    line.id = id;
    line.fails = 0;
    line.last = Result::Ok;
    line.op = op;
    line.flags = static_cast<uint8_t>((everyMs == 0 ? kOnDemand : 0) |
                                      (id == 0 ? kBroadcast : 0));
    return static_cast<int8_t>(used_++);
}
int8_t PollTable::readHolding(uint8_t id, uint16_t address, uint16_t count,
                              uint16_t* values, uint16_t everyMs) {
    return add(Op::ReadHolding, id, address, count, values, everyMs);
}
int8_t PollTable::readInputs(uint8_t id, uint16_t address, uint16_t count,
                             uint16_t* values, uint16_t everyMs) {
    return add(Op::ReadInputs, id, address, count, values, everyMs);
}
int8_t PollTable::readCoils(uint8_t id, uint16_t address, uint16_t count,
                            bool* values, uint16_t everyMs) {
    return add(Op::ReadCoils, id, address, count, values, everyMs);
}
int8_t PollTable::readDiscretes(uint8_t id, uint16_t address, uint16_t count,
                                bool* values, uint16_t everyMs) {
    return add(Op::ReadDiscretes, id, address, count, values, everyMs);
}
int8_t PollTable::writeHolding(uint8_t id, uint16_t address, uint16_t count,
                               const uint16_t* values, uint16_t everyMs) {
    return add(Op::WriteHolding, id, address, count,
               const_cast<uint16_t*>(values), everyMs);
}
int8_t PollTable::writeCoils(uint8_t id, uint16_t address, uint16_t count,
                             const bool* values, uint16_t everyMs) {
    return add(Op::WriteCoils, id, address, count, const_cast<bool*>(values), everyMs);
}
bool PollTable::request(int8_t entry) {
    if (entry < 0 || static_cast<uint8_t>(entry) >= used_) return false;
    Line& line = lines_[static_cast<uint8_t>(entry)];
    line.flags = static_cast<uint8_t>(line.flags | kQueued);
    return true;
}
void PollTable::onDone(void* context, Result result, const Frame&) {
    static_cast<PollTable*>(context)->complete(result);
}
void PollTable::complete(Result result) {
    busy_ = false;
    if (current_ < 0) return;
    Line& line = lines_[static_cast<uint8_t>(current_)];
    line.last = result;
    line.flags = static_cast<uint8_t>(line.flags | kDone);
    if (result == Result::Ok) {
        line.fails = 0;
    } else if (line.fails < 255) {
        ++line.fails;
    }
    current_ = -1;
}
bool PollTable::start(Line& line) {
    switch (line.op) {
        case Op::ReadHolding:
            return client_.readHolding(line.id, line.address, line.count,
                                       static_cast<uint16_t*>(line.values),
                                       &PollTable::onDone, this);
        case Op::ReadInputs:
            return client_.readInputRegisters(line.id, line.address, line.count,
                                              static_cast<uint16_t*>(line.values),
                                              &PollTable::onDone, this);
        case Op::ReadCoils:
            return client_.readCoils(line.id, line.address, line.count,
                                     static_cast<bool*>(line.values),
                                     &PollTable::onDone, this);
        case Op::ReadDiscretes:
            return client_.readDiscreteInputs(line.id, line.address, line.count,
                                              static_cast<bool*>(line.values),
                                              &PollTable::onDone, this);
        case Op::WriteHolding: {
            const uint16_t* words = static_cast<const uint16_t*>(line.values);
            return (line.count == 1)
                ? client_.writeSingle(line.id, line.address, words[0],
                                      &PollTable::onDone, this)
                : client_.writeHolding(line.id, line.address, words, line.count,
                                       &PollTable::onDone, this);
        }
        case Op::WriteCoils: {
            const bool* bits = static_cast<const bool*>(line.values);
            return (line.count == 1)
                ? client_.writeCoil(line.id, line.address, bits[0],
                                    &PollTable::onDone, this)
                : client_.writeCoils(line.id, line.address, bits, line.count,
                                     &PollTable::onDone, this);
        }
    }
    return false;
}
bool PollTable::startBroadcast(Line& line) {
    // Size the PDU before writing into it.  add() already rejects out-of-range
    // counts, but a broadcast must not depend on that check: the Frame has a
    // fixed 253-byte PDU and an overrun here corrupts the stack.
    const uint16_t pduSize = (line.op == Op::WriteCoils)
        ? (line.count == 1 ? 5 : static_cast<uint16_t>(6 + (line.count + 7) / 8))
        : (line.count == 1 ? 5 : static_cast<uint16_t>(6 + line.count * 2));
    if (pduSize > kMaxPdu) return false;
    Frame request;
    request.unit = 0;
    request.response = false;
    if (line.op == Op::WriteCoils) {
        const bool* bits = static_cast<const bool*>(line.values);
        if (line.count == 1) {
            request.size = pduSize;
            request.pdu[0] = 0x05;
            writeU16(request.pdu + 1, line.address);
            writeU16(request.pdu + 3, bits[0] ? 0xFF00 : 0x0000);
        } else {
            const uint16_t bytes = static_cast<uint16_t>((line.count + 7) / 8);
            request.size = pduSize;
            request.pdu[0] = 0x0F;
            writeU16(request.pdu + 1, line.address);
            writeU16(request.pdu + 3, line.count);
            request.pdu[5] = static_cast<uint8_t>(bytes);
            for (uint16_t i = 0; i < bytes; ++i) request.pdu[6 + i] = 0;
            for (uint16_t i = 0; i < line.count; ++i) {
                if (bits[i]) request.pdu[6 + (i >> 3)] |= static_cast<uint8_t>(1U << (i & 7U));
            }
        }
    } else {
        const uint16_t* words = static_cast<const uint16_t*>(line.values);
        if (line.count == 1) {
            request.size = pduSize;
            request.pdu[0] = 0x06;
            writeU16(request.pdu + 1, line.address);
            writeU16(request.pdu + 3, words[0]);
        } else {
            const uint16_t bytes = static_cast<uint16_t>(line.count * 2);
            request.size = pduSize;
            request.pdu[0] = 0x10;
            writeU16(request.pdu + 1, line.address);
            writeU16(request.pdu + 3, line.count);
            request.pdu[5] = static_cast<uint8_t>(bytes);
            for (uint16_t i = 0; i < line.count; ++i) writeU16(request.pdu + 6 + i * 2, words[i]);
        }
    }
    return client_.requestRaw(request, nullptr, nullptr) != 0;
}
void PollTable::task() {
    client_.task();
    if (busy_ || used_ == 0) return;
    const uint32_t at = now();
    for (uint8_t n = 0; n < used_; ++n) {
        const uint8_t index = static_cast<uint8_t>((next_ + n) % used_);
        Line& line = lines_[index];
        bool due = false;
        const bool asked = line.queued();
        if (line.onDemand()) {
            due = asked;
        } else if (asked) {
            due = true;    // the application asked for it now (request())
        } else if (line.fails >= MODBUS_EASY_SLOW_AFTER) {
            // A failing line is polled slowly, never stopped.
            due = static_cast<int32_t>(at - (line.due + MODBUS_EASY_SLOW_MS)) >= 0;
        } else {
            due = static_cast<int32_t>(at - line.due) >= 0;
        }
        if (!due) continue;
        line.flags = static_cast<uint8_t>(line.flags & static_cast<uint8_t>(~kQueued));
        line.due = at + static_cast<uint32_t>(line.everyMs);
        next_ = static_cast<uint8_t>((index + 1) % used_);
        if (line.broadcast() && !client_.isSerialLine()) {
            // Broadcast exists only on a serial line; drop the line quietly.
            line.last = Result::InvalidArgument;
            line.flags = static_cast<uint8_t>(line.flags | kDone);
            if (line.fails < 255) ++line.fails;
            continue;
        }
        if (line.broadcast()) {
            const bool sent = startBroadcast(line);
            if (!sent) {
                const Result error = client_.lastError();
                if (error == Result::Busy) {
                    // Bus busy (turnaround, or the frame did not go out): not a
                    // failure; keep the request and retry on the next pass.
                    line.due = at;
                    if (line.onDemand() || asked) line.flags = static_cast<uint8_t>(line.flags | kQueued);
                } else {
                    // Definitive local failure (link lost, bad argument): this
                    // request is over.  pending() turns false; an on-demand line
                    // waits for another request(), a periodic one for its turn.
                    line.last = error;
                    line.flags = static_cast<uint8_t>(line.flags | kDone);
                    if (line.fails < 255) ++line.fails;
                }
                return;
            }
            line.last = Result::Ok;  // sent once, no answer expected
            line.flags = static_cast<uint8_t>(line.flags | kDone);
            line.fails = 0;
            return;
        }
        current_ = static_cast<int8_t>(index);
        busy_ = true;
        if (!start(line)) {
            busy_ = false;
            current_ = -1;
            if (client_.lastError() == Result::Busy) {
                line.due = at;                   // retry next pass, not a failure
                if (line.onDemand() || asked) line.flags = static_cast<uint8_t>(line.flags | kQueued);
            } else {
                if (line.fails < 255) ++line.fails;
                line.last = client_.lastError();
            }
        }
        return;
    }
}
bool PollTable::pending(int8_t entry) const {
    if (entry < 0 || static_cast<uint8_t>(entry) >= used_) return false;
    if (busy_ && current_ == entry) return true;
    return lines_[static_cast<uint8_t>(entry)].queued();
}
bool PollTable::ok(int8_t entry) const {
    if (entry < 0 || static_cast<uint8_t>(entry) >= used_) return false;
    const Line& line = lines_[static_cast<uint8_t>(entry)];
    return line.done() && line.fails == 0;
}
uint8_t PollTable::fails(int8_t entry) const {
    if (entry < 0 || static_cast<uint8_t>(entry) >= used_) return 255;
    return lines_[static_cast<uint8_t>(entry)].fails;
}
Result PollTable::lastResult(int8_t entry) const {
    if (entry < 0 || static_cast<uint8_t>(entry) >= used_) return Result::InvalidArgument;
    return lines_[static_cast<uint8_t>(entry)].last;
}
}
