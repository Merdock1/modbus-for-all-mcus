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
        ++stats_.transportErrors;
        lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
        if (callback) {
            Frame empty;
            empty.unit = frame.unit;
            empty.transactionId = frame.transactionId;
            empty.size = 0;
            callback(context, lastError_, empty);
        }
        return 0;
    }
    ++stats_.requests;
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

bool Client::readInputRegisters(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                                Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x04;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(frame, Op::ReadInputRegs, callback, context, values, nullptr, count) != 0;
}
bool Client::readDiscreteInputs(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                               Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadBits) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x02;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(frame, Op::ReadDiscrete, callback, context, nullptr, values, count) != 0;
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


bool Client::writeCoil(uint8_t unit, uint16_t address, bool value,
                       Callback callback, void* context) {
    Frame frame;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x05;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, value ? 0xFF00 : 0x0000);
    return submit(frame, Op::WriteCoil, callback, context) != 0;
}
bool Client::writeCoils(uint8_t unit, uint16_t address, const bool* values, uint16_t count,
                        Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxWriteBits) return false;
    const uint16_t bytes = static_cast<uint16_t>((count + 7) / 8);
    Frame frame;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(6 + bytes);
    frame.pdu[0] = 0x0F;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    frame.pdu[5] = static_cast<uint8_t>(bytes);
    memset(frame.pdu + 6, 0, bytes);
    for (uint16_t i = 0; i < count; ++i) {
        if (values[i]) frame.pdu[6 + (i >> 3)] |= static_cast<uint8_t>(1U << (i & 7U));
    }
    return submit(frame, Op::WriteCoils, callback, context) != 0;
}
bool Client::writeHolding(uint8_t unit, uint16_t address, const uint16_t* values, uint16_t count,
                          Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxWriteWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(6 + count * 2);
    frame.pdu[0] = 0x10;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    frame.pdu[5] = static_cast<uint8_t>(count * 2);
    for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 6 + i * 2, values[i]);
    return submit(frame, Op::WriteRegs, callback, context) != 0;
}

bool Client::maskWrite(uint8_t unit, uint16_t address, uint16_t andMask, uint16_t orMask,
                       Callback callback, void* context) {
    Frame frame;
    frame.unit = unit;
    frame.size = 7;
    frame.pdu[0] = 0x16;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, andMask);
    writeU16(frame.pdu + 5, orMask);
    return submit(frame, Op::MaskWrite, callback, context) != 0;
}
bool Client::readWriteHolding(uint8_t unit, uint16_t readAddress, uint16_t readCount,
                              uint16_t writeAddress, const uint16_t* writeValues, uint16_t writeCount,
                              uint16_t* readValues, Callback callback, void* context) {
    if (!readValues || !writeValues || readCount < 1 || readCount > kMaxReadWords ||
        writeCount < 1 || writeCount > kMaxWriteWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(10 + writeCount * 2);
    frame.pdu[0] = 0x17;
    writeU16(frame.pdu + 1, readAddress);
    writeU16(frame.pdu + 3, readCount);
    writeU16(frame.pdu + 5, writeAddress);
    writeU16(frame.pdu + 7, writeCount);
    frame.pdu[9] = static_cast<uint8_t>(writeCount * 2);
    for (uint16_t i = 0; i < writeCount; ++i) writeU16(frame.pdu + 10 + i * 2, writeValues[i]);
    return submit(frame, Op::ReadWrite, callback, context, readValues, nullptr, readCount) != 0;
}
bool Client::readFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                            uint16_t* values, Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = 9;
    frame.pdu[0] = 0x14;
    frame.pdu[1] = 7;
    frame.pdu[2] = 0x06;
    writeU16(frame.pdu + 3, file);
    writeU16(frame.pdu + 5, record);
    writeU16(frame.pdu + 7, count);
    return submit(frame, Op::ReadFile, callback, context, values, nullptr, count) != 0;
}
bool Client::writeFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                             const uint16_t* values, Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame frame;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(9 + count * 2);
    frame.pdu[0] = 0x15;
    frame.pdu[1] = static_cast<uint8_t>(7 + count * 2);
    frame.pdu[2] = 0x06;
    writeU16(frame.pdu + 3, file);
    writeU16(frame.pdu + 5, record);
    writeU16(frame.pdu + 7, count);
    for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 9 + i * 2, values[i]);
    return submit(frame, Op::WriteFile, callback, context) != 0;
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
    if (!port_.connected()) {
        for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
            if (!pending_[i].used) continue;
            ++stats_.transportErrors;
            lastError_ = Result::ConnectionLost;
            Frame empty;
            empty.unit = pending_[i].unit;
            empty.transactionId = pending_[i].transactionId;
            empty.size = 0;
            complete(pending_[i], Result::ConnectionLost, empty);
        }
        return;
    }
    Frame response;
    while (port_.receive(response)) {
        Pending* pending = match(response);
        if (!pending) continue;
        Result result = Result::Ok;
        if (response.size == 0) {
            result = Result::BadFrame;
        } else if (response.pdu[0] & 0x80) {
            result = (response.size >= 2) ? static_cast<Result>(response.pdu[1]) : Result::BadFrame;
            if (result != Result::BadFrame) ++stats_.exceptions;
        } else if (pending->op == Op::ReadHolding || pending->op == Op::ReadInputRegs) {
            const uint8_t expectedFc = (pending->op == Op::ReadHolding) ? 0x03 : 0x04;
            if (response.size != static_cast<uint16_t>(2 + pending->count * 2) ||
                response.pdu[0] != expectedFc || response.pdu[1] != pending->count * 2) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response.pdu + 2 + i * 2);
                }
            }
        } else if (pending->op == Op::ReadCoils || pending->op == Op::ReadDiscrete) {
            const uint8_t expectedFc = (pending->op == Op::ReadCoils) ? 0x01 : 0x02;
            const uint16_t bytes = static_cast<uint16_t>((pending->count + 7) / 8);
            if (response.size != static_cast<uint16_t>(2 + bytes) || response.pdu[0] != expectedFc ||
                response.pdu[1] != bytes) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->bits[i] = (response.pdu[2 + (i >> 3)] & (1U << (i & 7U))) != 0;
                }
            }
        } else if (pending->op == Op::WriteSingle) {
            if (response.size != 5 || response.pdu[0] != 0x06) result = Result::BadFrame;
        } else if (pending->op == Op::WriteCoil || pending->op == Op::WriteCoils ||
                   pending->op == Op::WriteRegs) {
            if (response.size != 5) result = Result::BadFrame;
        } else if (pending->op == Op::MaskWrite) {
            if (response.size != 7 || response.pdu[0] != 0x16) result = Result::BadFrame;
        } else if (pending->op == Op::ReadWrite) {
            if (response.size != static_cast<uint16_t>(2 + pending->count * 2) ||
                response.pdu[0] != 0x17 || response.pdu[1] != pending->count * 2) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response.pdu + 2 + i * 2);
                }
            }
        } else if (pending->op == Op::ReadFile) {
            const uint16_t expected = static_cast<uint16_t>(4 + pending->count * 2);
            if (response.size != expected || response.pdu[0] != 0x14 ||
                response.pdu[2] != static_cast<uint8_t>(pending->count * 2 + 1) ||
                response.pdu[3] != 0x06) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response.pdu + 4 + i * 2);
                }
            }
        } else if (pending->op == Op::WriteFile) {
            if (response.pdu[0] != 0x15) result = Result::BadFrame;
        }
        if (result == Result::BadFrame) {
            ++stats_.badFrames;
        } else if (result == Result::Ok) {
            ++stats_.responses;
        }
        lastError_ = result;
        Frame copy = response;
        complete(*pending, result, copy);
    }
    if (!clock_) return;
    const uint32_t now = static_cast<uint32_t>(clock_());
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& pending = pending_[i];
        if (!pending.used) continue;
        if (static_cast<uint32_t>(now - pending.started) <= timeoutMs_) continue;
        ++stats_.timeouts;
        lastError_ = Result::Timeout;
        Frame empty;
        empty.unit = pending.unit;
        empty.transactionId = pending.transactionId;
        empty.size = 0;
        complete(pending, Result::Timeout, empty);
    }
}
}
