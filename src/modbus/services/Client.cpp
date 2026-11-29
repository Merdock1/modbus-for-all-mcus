#include "Client.h"
#include <string.h>
#include "../Config.h"
namespace modbus {
Client::Client(Port& port, Clock clock, uint32_t timeoutMs)
    : port_(port), clock_(clock), timeoutMs_(timeoutMs) {}
uint16_t Client::submit(const Frame& request, Op op, Callback callback, void* context,
                        uint16_t* words, bool* bits, uint16_t count) {
    if (!port_.usesTransactionIds()) {
        for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
            if (pending_[i].used) return 0;  // one outstanding RTU request
        }
    }
    Pending* slot = nullptr;
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        if (!pending_[i].used) { slot = &pending_[i]; break; }
    }
    if (!slot) return 0;
    Frame frame = request;
    frame.response = false;
    if (port_.usesTransactionIds()) {
        frame.transactionId = nextTransactionId_++;
        if (nextTransactionId_ == 0) nextTransactionId_ = 1;
    } else {
        frame.transactionId = 0;
    }
    slot->used = true;
    slot->transactional = port_.usesTransactionIds();
    slot->transactionId = frame.transactionId;
    slot->unit = frame.unit;
    slot->peer = frame.peer;
    slot->started = clock_ ? static_cast<uint32_t>(clock_()) : 0;
    slot->callback = callback;
    slot->context = context;
    slot->op = op;
    slot->words = words;
    slot->bits = bits;
    slot->count = count;
    if (!port_.send(frame)) {
        slot->used = false;
        return 0;
    }
    return frame.transactionId ? frame.transactionId : 1;
}
uint16_t Client::requestRaw(const Frame& request, Callback callback, void* context) {
    return submit(request, Op::Raw, callback, context);
}
bool Client::readHolding(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                         Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x03;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(frame, Op::ReadHolding, callback, context, values, nullptr, count) != 0;
}
bool Client::readCoils(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                       Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadBits) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x01;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(frame, Op::ReadCoils, callback, context, nullptr, values, count) != 0;
}
bool Client::writeSingle(uint8_t unit, uint16_t address, uint16_t value,
                         Callback callback, void* context) {
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x06;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, value);
    return submit(frame, Op::WriteSingle, callback, context) != 0;
}
Client::Pending* Client::match(const Frame& response) {
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& p = pending_[i];
        if (!p.used) continue;
        if (p.transactional) {
            if (response.transactionId != p.transactionId) continue;
            if (p.peer != 0 && response.peer != 0 && p.peer != response.peer) continue;
            return &p;
        }
        if (response.unit == p.unit) return &p;
    }
    return nullptr;
}
void Client::complete(Pending& pending, Result result, const Frame& response) {
    Callback callback = pending.callback;
    void* context = pending.context;
    pending.used = false;
    if (callback) callback(context, result, response);
}
void Client::task() {
    port_.task();
    Frame response;
    while (port_.receive(response)) {
        Pending* pending = match(response);
        if (!pending) continue;
        Result result = Result::Ok;
        if (response.size == 0) {
            result = Result::BadFrame;
        } else if (response.pdu[0] & 0x80) {
            result = (response.size >= 2) ? static_cast<Result>(response.pdu[1]) : Result::BadFrame;
        } else if (pending->op == Op::ReadHolding) {
            if (response.size != static_cast<uint16_t>(2 + pending->count * 2) ||
                response.pdu[0] != 0x03 || response.pdu[1] != pending->count * 2) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response.pdu + 2 + i * 2);
                }
            }
        } else if (pending->op == Op::ReadCoils) {
            const uint16_t bytes = static_cast<uint16_t>((pending->count + 7) / 8);
            if (response.size != static_cast<uint16_t>(2 + bytes) || response.pdu[0] != 0x01 ||
                response.pdu[1] != bytes) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->bits[i] = (response.pdu[2 + (i >> 3)] & (1U << (i & 7U))) != 0;
                }
            }
        } else if (pending->op == Op::WriteSingle) {
            if (response.size != 5 || response.pdu[0] != 0x06) result = Result::BadFrame;
        }
        Frame copy = response;
        complete(*pending, result, copy);
    }
    if (!clock_) return;
    const uint32_t now = static_cast<uint32_t>(clock_());
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& pending = pending_[i];
        if (!pending.used) continue;
        if (static_cast<uint32_t>(now - pending.started) <= timeoutMs_) continue;
        Frame empty;
        empty.unit = pending.unit;
        empty.transactionId = pending.transactionId;
        empty.size = 0;
        complete(pending, Result::Timeout, empty);
    }
}
}
