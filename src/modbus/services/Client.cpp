#include "Client.h"
#include <string.h>
#include "../Config.h"
namespace modbus {
namespace {
bool isBroadcastWrite(uint8_t fc) {
    return fc == 0x05 || fc == 0x06 || fc == 0x0F || fc == 0x10 || fc == 0x16;
}
}
Client::Client(Port& port, Clock clock, uint32_t timeoutMs)
    : port_(port), clock_(clock), timeoutMs_(timeoutMs) {}
uint16_t Client::submit(Op op, Callback callback, void* context,
                        uint16_t* words, bool* bits, uint16_t count) {
    Frame& request = request_;
    if (request.size < 1 || request.size > kMaxPdu) {
        lastError_ = Result::InvalidArgument;
        return 0;
    }
    if (port_.isSerialLine() && request.unit == kBroadcastUnit) {
        if (!isBroadcastWrite(request.pdu[0])) {
            lastError_ = Result::InvalidArgument;
            return 0;
        }
        const uint32_t now = clock_ ? static_cast<uint32_t>(clock_()) : 0;
        if (static_cast<int32_t>(turnaroundUntil_ - now) > 0) {
            lastError_ = Result::Busy;
            return 0;
        }
        request.transactionId = 0;
        if (!port_.send(request)) {
            ++stats_.transportErrors;
            lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
            return 0;
        }
        ++stats_.requests;
        lastError_ = Result::Ok;
        turnaroundUntil_ = now + 100;
        if (callback) {
            response_.unit = request.unit;
            response_.size = 0;
            callback(context, Result::Ok, response_);
        }
        return 1;
    }
    if (!port_.usesTransactionIds()) {
        for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
            if (pending_[i].used) {
                lastError_ = Result::Busy;
                return 0;  // one outstanding RTU request
            }
        }
    }
    Pending* slot = nullptr;
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        if (!pending_[i].used) { slot = &pending_[i]; break; }
    }
    if (!slot) return 0;
    request.response = false;
    if (port_.usesTransactionIds()) {
        request.transactionId = nextTransactionId_++;
        if (nextTransactionId_ == 0) nextTransactionId_ = 1;
    } else {
        request.transactionId = 0;
    }
    slot->used = true;
    slot->transactional = port_.usesTransactionIds();
    slot->transactionId = request.transactionId;
    slot->unit = request.unit;
    slot->peer = request.peer;
    slot->started = clock_ ? static_cast<uint32_t>(clock_()) : 0;
    slot->callback = callback;
    slot->context = context;
    slot->op = op;
    slot->function = request.pdu[0];
    slot->echoLength = static_cast<uint8_t>(request.size > 8 ? 8 : request.size);
    memcpy(slot->echo, request.pdu, slot->echoLength);
    slot->words = words;
    slot->bits = bits;
    slot->count = count;
    if (!port_.send(request)) {
        slot->used = false;
        ++stats_.transportErrors;
        lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
        if (callback) {
            response_.unit = request.unit;
            response_.transactionId = request.transactionId;
            response_.size = 0;
            callback(context, lastError_, response_);
        }
        return 0;
    }
    ++stats_.requests;
    return request.transactionId ? request.transactionId : 1;
}
uint16_t Client::requestRaw(const Frame& request, Callback callback, void* context) {
    request_ = request;
    return submit(Op::Raw, callback, context);
}
bool Client::readHolding(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                         Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x03;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(Op::ReadHolding, callback, context, values, nullptr, count) != 0;
}

bool Client::readInputRegisters(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                                Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x04;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(Op::ReadInputRegs, callback, context, values, nullptr, count) != 0;
}
bool Client::readDiscreteInputs(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                               Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadBits) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x02;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(Op::ReadDiscrete, callback, context, nullptr, values, count) != 0;
}

bool Client::readCoils(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                       Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadBits) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x01;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    return submit(Op::ReadCoils, callback, context, nullptr, values, count) != 0;
}
bool Client::writeSingle(uint8_t unit, uint16_t address, uint16_t value,
                         Callback callback, void* context) {
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x06;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, value);
    return submit(Op::WriteSingle, callback, context) != 0;
}


bool Client::writeCoil(uint8_t unit, uint16_t address, bool value,
                       Callback callback, void* context) {
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 5;
    frame.pdu[0] = 0x05;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, value ? 0xFF00 : 0x0000);
    return submit(Op::WriteCoil, callback, context) != 0;
}
bool Client::writeCoils(uint8_t unit, uint16_t address, const bool* values, uint16_t count,
                        Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxWriteBits) return false;
    const uint16_t bytes = static_cast<uint16_t>((count + 7) / 8);
    Frame& frame = request_;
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
    return submit(Op::WriteCoils, callback, context) != 0;
}
bool Client::writeHolding(uint8_t unit, uint16_t address, const uint16_t* values, uint16_t count,
                          Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxWriteWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(6 + count * 2);
    frame.pdu[0] = 0x10;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, count);
    frame.pdu[5] = static_cast<uint8_t>(count * 2);
    for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 6 + i * 2, values[i]);
    return submit(Op::WriteRegs, callback, context) != 0;
}

bool Client::maskWrite(uint8_t unit, uint16_t address, uint16_t andMask, uint16_t orMask,
                       Callback callback, void* context) {
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 7;
    frame.pdu[0] = 0x16;
    writeU16(frame.pdu + 1, address);
    writeU16(frame.pdu + 3, andMask);
    writeU16(frame.pdu + 5, orMask);
    return submit(Op::MaskWrite, callback, context) != 0;
}
bool Client::readWriteHolding(uint8_t unit, uint16_t readAddress, uint16_t readCount,
                              uint16_t writeAddress, const uint16_t* writeValues, uint16_t writeCount,
                              uint16_t* readValues, Callback callback, void* context) {
    if (!readValues || !writeValues || readCount < 1 || readCount > kMaxReadWords ||
        writeCount < 1 || writeCount > kMaxFc17WriteWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(10 + writeCount * 2);
    frame.pdu[0] = 0x17;
    writeU16(frame.pdu + 1, readAddress);
    writeU16(frame.pdu + 3, readCount);
    writeU16(frame.pdu + 5, writeAddress);
    writeU16(frame.pdu + 7, writeCount);
    frame.pdu[9] = static_cast<uint8_t>(writeCount * 2);
    for (uint16_t i = 0; i < writeCount; ++i) writeU16(frame.pdu + 10 + i * 2, writeValues[i]);
    return submit(Op::ReadWrite, callback, context, readValues, nullptr, readCount) != 0;
}
bool Client::readFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                            uint16_t* values, Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxFileRecordReadWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = 9;
    frame.pdu[0] = 0x14;
    frame.pdu[1] = 7;
    frame.pdu[2] = 0x06;
    writeU16(frame.pdu + 3, file);
    writeU16(frame.pdu + 5, record);
    writeU16(frame.pdu + 7, count);
    return submit(Op::ReadFile, callback, context, values, nullptr, count) != 0;
}
bool Client::writeFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                             const uint16_t* values, Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxFileRecordWriteWords) return false;
    Frame& frame = request_;
    frame.unit = unit;
    frame.size = static_cast<uint16_t>(9 + count * 2);
    frame.pdu[0] = 0x15;
    frame.pdu[1] = static_cast<uint8_t>(7 + count * 2);
    frame.pdu[2] = 0x06;
    writeU16(frame.pdu + 3, file);
    writeU16(frame.pdu + 5, record);
    writeU16(frame.pdu + 7, count);
    for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 9 + i * 2, values[i]);
    return submit(Op::WriteFile, callback, context) != 0;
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
            response_.unit = pending_[i].unit;
            response_.transactionId = pending_[i].transactionId;
            response_.size = 0;
            complete(pending_[i], Result::ConnectionLost, response_);
        }
        return;
    }
    while (port_.receive(response_)) {
        Pending* pending = match(response_);
        if (!pending) continue;
        Result result = Result::Ok;
        lastException_ = 0;
        if (response_.size == 0) {
            result = Result::BadFrame;
        } else if (response_.pdu[0] & 0x80) {
            if (response_.size < 2 || response_.pdu[0] != static_cast<uint8_t>(pending->function | 0x80U)) {
                result = Result::BadFrame;
            } else {
                lastException_ = response_.pdu[1];
                result = Result::ExceptionReceived;
                ++stats_.exceptions;
            }
        } else if (response_.pdu[0] != pending->function) {
            result = Result::BadFrame;
        } else if (pending->op == Op::ReadHolding || pending->op == Op::ReadInputRegs) {
            const uint8_t expectedFc = (pending->op == Op::ReadHolding) ? 0x03 : 0x04;
            if (response_.size != static_cast<uint16_t>(2 + pending->count * 2) ||
                response_.pdu[0] != expectedFc || response_.pdu[1] != pending->count * 2) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response_.pdu + 2 + i * 2);
                }
            }
        } else if (pending->op == Op::ReadCoils || pending->op == Op::ReadDiscrete) {
            const uint8_t expectedFc = (pending->op == Op::ReadCoils) ? 0x01 : 0x02;
            const uint16_t bytes = static_cast<uint16_t>((pending->count + 7) / 8);
            if (response_.size != static_cast<uint16_t>(2 + bytes) || response_.pdu[0] != expectedFc ||
                response_.pdu[1] != bytes) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->bits[i] = (response_.pdu[2 + (i >> 3)] & (1U << (i & 7U))) != 0;
                }
            }
        } else if (pending->op == Op::WriteSingle) {
            if (response_.size != 5 || memcmp(response_.pdu + 1, pending->echo + 1, 4) != 0) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::WriteCoil || pending->op == Op::WriteCoils ||
                   pending->op == Op::WriteRegs) {
            if (response_.size != 5 || memcmp(response_.pdu + 1, pending->echo + 1, 4) != 0) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::MaskWrite) {
            if (response_.size != 7 || memcmp(response_.pdu + 1, pending->echo + 1, 6) != 0) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::ReadWrite) {
            if (response_.size != static_cast<uint16_t>(2 + pending->count * 2) ||
                response_.pdu[0] != 0x17 || response_.pdu[1] != pending->count * 2) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response_.pdu + 2 + i * 2);
                }
            }
        } else if (pending->op == Op::ReadFile) {
            const uint16_t expected = static_cast<uint16_t>(4 + pending->count * 2);
            if (response_.size != expected || response_.pdu[0] != 0x14 ||
                response_.pdu[2] != static_cast<uint8_t>(pending->count * 2 + 1) ||
                response_.pdu[3] != 0x06) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response_.pdu + 4 + i * 2);
                }
            }
        } else if (pending->op == Op::WriteFile) {
            if (response_.pdu[0] != 0x15) result = Result::BadFrame;
        }
        if (result == Result::BadFrame) {
            ++stats_.badFrames;
        } else if (result == Result::Ok) {
            ++stats_.responses;
        }
        lastError_ = result;
        complete(*pending, result, response_);
    }
    if (!clock_) return;
    const uint32_t now = static_cast<uint32_t>(clock_());
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& pending = pending_[i];
        if (!pending.used) continue;
        if (static_cast<uint32_t>(now - pending.started) <= timeoutMs_) continue;
        ++stats_.timeouts;
        lastError_ = Result::Timeout;
        response_.unit = pending.unit;
        response_.transactionId = pending.transactionId;
        response_.size = 0;
        complete(pending, Result::Timeout, response_);
    }
}
}
