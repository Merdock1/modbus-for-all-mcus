#include "Client.h"
#include <string.h>
#include "../Config.h"
#include "../core/Pdu.h"
namespace modbus {
namespace {
// SL 2.1 / 2.4.1: turnaround delay after a broadcast (typically 100-200 ms at
// 9600 bps); it must be long enough for every slave to process the request.
constexpr uint32_t kTurnaroundMs = 100;
// CRC-16 (polynomial 0xA001) of a PDU, used to compare a FC21 echo with the
// request without keeping the whole request (up to 253 bytes) per transaction.
uint16_t pduCrc(const uint8_t* data, uint16_t length) {
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001U)
                                                        : static_cast<uint16_t>(crc >> 1);
    }
    return crc;
}
bool fileRecordOk(uint16_t file, uint16_t record) {
    return file >= 1 && record <= 0x270F;
}
}
Client::Client(Port& port, Clock clock, uint32_t timeoutMs)
    : port_(port), clock_(clock), timeoutMs_(timeoutMs) {}
uint16_t Client::submit(Op op, Callback callback, void* context,
                        uint16_t* words, bool* bits, uint16_t count,
                        uint8_t* bytes, uint16_t bytesCapacity,
                        uint16_t* aux, uint16_t* countOut,
                        const FileRecord* records, uint8_t recordCount) {
    Frame& request = request_;
    if (request.size < 1 || request.size > kMaxPdu) {
        lastError_ = Result::InvalidArgument;
        return 0;
    }
    // MODBUS over Serial Line V1.02, 2.2: addresses 248-255 are reserved, so a
    // serial master never sends a request to them.
    if (port_.isSerialLine() && request.unit > 247) {
        lastError_ = Result::InvalidArgument;
        return 0;
    }
    if (port_.isSerialLine() && request.unit == kBroadcastUnit &&
        !isBroadcastWrite(request.pdu[0])) {
        lastError_ = Result::InvalidArgument;
        return 0;
    }
    if (port_.isSerialLine()) {
        if (turnaroundActive_) {
            const uint32_t now = clock_ ? static_cast<uint32_t>(clock_()) : 0;
            if (static_cast<uint32_t>(now - turnaroundStart_) < kTurnaroundMs) {
                lastError_ = Result::Busy;
                return 0;
            }
            turnaroundActive_ = false;
        }
        if (request.unit == kBroadcastUnit) {
            for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
                if (pending_[i].used) {
                    lastError_ = Result::Busy;
                    return 0;
                }
            }
        }
    }
    if (port_.isSerialLine() && request.unit == kBroadcastUnit) {
        request.transactionId = 0;
        // The serial ports send a broadcast synchronously: send() returns when the
        // last character has left the UART (RtuPort keeps unit 0 off its background
        // path).  A frame that failed part way carries no valid CRC/LRC (SL 2.5.1.2,
        // 2.5.2.2), so no slave can have executed it and Busy (retry) is safe.
        if (!port_.send(request)) {
            ++stats_.transportErrors;
            lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
            return 0;
        }
        ++stats_.requests;
        lastError_ = Result::Ok;
        // SL 2.4.1: the turnaround delay starts when the broadcast has been sent.
        turnaroundStart_ = clock_ ? static_cast<uint32_t>(clock_()) : 0;
        turnaroundActive_ = true;
        if (callback) {
            Frame& response = request_;  // no response frame exists for broadcast
            response.unit = request.unit;
            response.size = 0;
            callback(context, Result::Ok, response);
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
    if (!slot) {
        lastError_ = Result::Busy;
        return 0;
    }
    request.response = false;
    request.transactionId = port_.usesTransactionIds() ? allocateTransactionId() : 0;
    slot->used = true;
    slot->transactional = port_.usesTransactionIds();
    slot->transactionId = request.transactionId;
    slot->unit = request.unit;
    slot->peer = request.peer;
    slot->timeoutMs = nextTimeoutMs_ ? nextTimeoutMs_ : timeoutMs_;
    nextTimeoutMs_ = 0;
    slot->callback = callback;
    slot->context = context;
    slot->op = op;
    slot->function = request.pdu[0];
    slot->echoLength = static_cast<uint8_t>(request.size > 8 ? 8 : request.size);
    memcpy(slot->echo, request.pdu, slot->echoLength);
    if (op == Op::WriteFile || op == Op::WriteFileMulti) {
        // APP 6.15: "The normal response is an echo of the request".  Keep its
        // length and CRC so the whole echo can be checked.
        writeU16(slot->echo, request.size);
        writeU16(slot->echo + 2, pduCrc(request.pdu, request.size));
    }
    slot->words = words;
    slot->bits = bits;
    slot->bytes = bytes;
    slot->bytesCapacity = bytesCapacity;
    slot->aux = aux;
    slot->countOut = countOut;
    slot->records = records;
    slot->recordCount = recordCount;
    slot->count = count;
    // A serial line can still hold a late answer for an earlier request.  Drop
    // it before sending so it cannot be matched to this request (N1).
    if (port_.isSerialLine()) port_.discardInput();
    if (!port_.send(request)) {
        slot->used = false;
        ++stats_.transportErrors;
        lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
        // Return the failure once, through the return value/lastError().  A
        // callback here would run before the caller even receives this return.
        return 0;
    }
    // SL 2.4.1, figure 7: the response time-out starts when the request has been
    // sent.  The serial ports send in blocking mode, so this is the end of the
    // frame; with MODBUS_RTU_BACKGROUND_TX=1 send() returns while the frame is
    // still leaving, and the time-out also covers that transmission time.
    slot->started = clock_ ? static_cast<uint32_t>(clock_()) : 0;
    ++stats_.requests;
    return request.transactionId ? request.transactionId : 1;
}
uint16_t Client::requestRaw(const Frame& request, Callback callback, void* context) {
    request_ = request;
    return submit(Op::Raw, callback, context);
}
bool Client::readHolding(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                         Callback callback, void* context) {
    if (!values || count < 1 || count > kMaxReadWords) return invalidArgument();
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
    if (!values || count < 1 || count > kMaxReadWords) return invalidArgument();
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
    if (!values || count < 1 || count > kMaxReadBits) return invalidArgument();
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
    if (!values || count < 1 || count > kMaxReadBits) return invalidArgument();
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
    if (!values || count < 1 || count > kMaxWriteBits) return invalidArgument();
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
    if (!values || count < 1 || count > kMaxWriteWords) return invalidArgument();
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
        writeCount < 1 || writeCount > kMaxFc17WriteWords) return invalidArgument();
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
    if (!values || !fileRecordOk(file, record) || count < 1 ||
        count > kMaxFileRecordReadWords) return invalidArgument();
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
    if (!values || !fileRecordOk(file, record) || count < 1 ||
        count > kMaxFileRecordWriteWords) return invalidArgument();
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


bool Client::readExceptionStatus(uint8_t unit, uint8_t* status,
                                 Callback callback, void* context) {
    if (!status) return invalidArgument();
    request_.unit = unit;
    request_.size = 1;
    request_.pdu[0] = 0x07;
    return submit(Op::ReadExceptionStatus, callback, context, nullptr, nullptr, 0, status, 1) != 0;
}
bool Client::diagnostics(uint8_t unit, uint16_t subfunction, uint16_t data, uint16_t* result,
                         Callback callback, void* context) {
    if (!result) return invalidArgument();
    request_.unit = unit;
    request_.size = 5;
    request_.pdu[0] = 0x08;
    writeU16(request_.pdu + 1, subfunction);
    writeU16(request_.pdu + 3, data);
    return submit(Op::Diagnostics, callback, context, nullptr, nullptr, 0, nullptr, 0, result) != 0;
}
bool Client::readCommEventCounter(uint8_t unit, uint16_t* status, uint16_t* eventCount,
                                  Callback callback, void* context) {
    if (!status || !eventCount) return invalidArgument();
    request_.unit = unit;
    request_.size = 1;
    request_.pdu[0] = 0x0B;
    return submit(Op::CommEventCounter, callback, context, nullptr, nullptr, 0,
                  nullptr, 0, eventCount, status) != 0;
}
bool Client::readCommEventLog(uint8_t unit, uint8_t* buffer, uint16_t capacity, uint16_t* length,
                              Callback callback, void* context) {
    if (!buffer || capacity == 0 || !length) return invalidArgument();
    request_.unit = unit;
    request_.size = 1;
    request_.pdu[0] = 0x0C;
    return submit(Op::CommEventLog, callback, context, nullptr, nullptr, 0,
                  buffer, capacity, nullptr, length) != 0;
}
bool Client::reportServerId(uint8_t unit, uint8_t* buffer, uint16_t capacity, uint16_t* length,
                            Callback callback, void* context) {
    if (!buffer || capacity == 0 || !length) return invalidArgument();
    request_.unit = unit;
    request_.size = 1;
    request_.pdu[0] = 0x11;
    return submit(Op::ReportServerId, callback, context, nullptr, nullptr, 0,
                  buffer, capacity, nullptr, length) != 0;
}
bool Client::readFifo(uint8_t unit, uint16_t address, uint16_t* values, uint16_t capacity,
                      uint16_t* count, Callback callback, void* context) {
    if (!values || capacity == 0 || !count) return invalidArgument();
    request_.unit = unit;
    request_.size = 3;
    request_.pdu[0] = 0x18;
    writeU16(request_.pdu + 1, address);
    return submit(Op::ReadFifo, callback, context, values, nullptr, capacity,
                  nullptr, 0, nullptr, count) != 0;
}
bool Client::readDeviceId(uint8_t unit, uint8_t readCode, uint8_t objectId,
                          uint8_t* buffer, uint16_t capacity, uint16_t* length,
                          Callback callback, void* context) {
    if (!buffer || capacity == 0 || !length) return invalidArgument();
    request_.unit = unit;
    request_.size = 4;
    request_.pdu[0] = 0x2B;
    request_.pdu[1] = 0x0E;
    request_.pdu[2] = readCode;
    request_.pdu[3] = objectId;
    return submit(Op::ReadDeviceId, callback, context, nullptr, nullptr, 0,
                  buffer, capacity, nullptr, length) != 0;
}


bool Client::readFileRecords(uint8_t unit, const FileRecord* records, uint8_t recordCount,
                             uint16_t* values, uint16_t totalWords,
                             Callback callback, void* context) {
    if (!records || recordCount == 0 || !values || totalWords == 0) return invalidArgument();
    const uint16_t requestSize = static_cast<uint16_t>(2 + 7 * recordCount);
    if (requestSize > kMaxPdu) return invalidArgument();
    request_.unit = unit;
    request_.size = requestSize;
    request_.pdu[0] = 0x14;
    request_.pdu[1] = static_cast<uint8_t>(7 * recordCount);
    uint16_t offset = 2;
    uint16_t words = 0;
    for (uint8_t i = 0; i < recordCount; ++i) {
        const FileRecord& rec = records[i];
        if (!fileRecordOk(rec.file, rec.record) || rec.count < 1 ||
            rec.count > kMaxFileRecordReadWords || words + rec.count > totalWords) return invalidArgument();
        request_.pdu[offset++] = 0x06;
        writeU16(request_.pdu + offset, rec.file); offset += 2;
        writeU16(request_.pdu + offset, rec.record); offset += 2;
        writeU16(request_.pdu + offset, rec.count); offset += 2;
        words = static_cast<uint16_t>(words + rec.count);
    }
    return submit(Op::ReadFileMulti, callback, context, values, nullptr, totalWords,
                  nullptr, 0, nullptr, nullptr, records, recordCount) != 0;
}
bool Client::writeFileRecords(uint8_t unit, const FileRecord* records, uint8_t recordCount,
                              const uint16_t* values, uint16_t totalWords,
                              Callback callback, void* context) {
    if (!records || recordCount == 0 || !values || totalWords == 0) return invalidArgument();
    uint32_t requestSize = 2;
    uint16_t words = 0;
    for (uint8_t i = 0; i < recordCount; ++i) {
        const FileRecord& rec = records[i];
        if (!fileRecordOk(rec.file, rec.record) || rec.count < 1 ||
            rec.count > kMaxFileRecordWriteWords || words + rec.count > totalWords) return invalidArgument();
        requestSize += 7U + 2U * rec.count;
        words = static_cast<uint16_t>(words + rec.count);
    }
    if (requestSize > kMaxPdu) return invalidArgument();
    request_.unit = unit;
    request_.size = static_cast<uint16_t>(requestSize);
    request_.pdu[0] = 0x15;
    request_.pdu[1] = static_cast<uint8_t>(requestSize - 2);
    uint16_t offset = 2;
    uint16_t valueIndex = 0;
    for (uint8_t i = 0; i < recordCount; ++i) {
        const FileRecord& rec = records[i];
        request_.pdu[offset++] = 0x06;
        writeU16(request_.pdu + offset, rec.file); offset += 2;
        writeU16(request_.pdu + offset, rec.record); offset += 2;
        writeU16(request_.pdu + offset, rec.count); offset += 2;
        for (uint16_t j = 0; j < rec.count; ++j) {
            writeU16(request_.pdu + offset, values[valueIndex++]);
            offset += 2;
        }
    }
    return submit(Op::WriteFileMulti, callback, context, nullptr, nullptr, totalWords,
                  nullptr, 0, nullptr, nullptr, records, recordCount) != 0;
}


bool Client::readDeviceIdAll(uint8_t unit, uint8_t readCode, uint8_t* buffer, uint16_t capacity,
                             uint16_t* length, Callback callback, void* context) {
    if (!buffer || capacity == 0 || !length || readCode < 1 || readCode > 4) return invalidArgument();
    request_.unit = unit;
    request_.size = 4;
    request_.pdu[0] = 0x2B;
    request_.pdu[1] = 0x0E;
    request_.pdu[2] = readCode;
    // APP 6.21: "For the first transaction, the client must set the Object Id to 0".
    request_.pdu[3] = 0x00;
    const uint16_t tid = submit(Op::ReadDeviceIdAll, callback, context, nullptr, nullptr, 0,
                                buffer, capacity, nullptr, length);
    if (tid == 0) return false;
    Pending* pending = match(request_);
    if (pending) {
        pending->deviceLength = 0;
        pending->deviceNext = request_.pdu[3];
        pending->deviceReadCode = readCode;
    }
    *length = 0;
    return true;
}
bool Client::restartDevicePage(Pending& pending) {
    request_.unit = pending.unit;
    request_.size = 4;
    request_.pdu[0] = 0x2B;
    request_.pdu[1] = 0x0E;
    request_.pdu[2] = pending.deviceReadCode;
    request_.pdu[3] = pending.deviceNext;
    request_.transactionId = port_.usesTransactionIds() ? allocateTransactionId() : 0;
    pending.transactionId = request_.transactionId;
    pending.function = request_.pdu[0];
    // The timeout covers the whole identification, not one page: a server that
    // answers slowly must not be able to extend the operation indefinitely by
    // sending one page just before each deadline.
    if (!port_.send(request_)) {
        lastError_ = port_.connected() ? Result::Busy : Result::ConnectionLost;
        return false;
    }
    return true;
}

// TCP Implementation Guide V1.0b, 4.4.1.2: "at a time, on a TCP connection, this
// identifier must be unique".  After the 16-bit counter wraps, skip any id that a
// request still waiting for its answer holds.  0 is never used (it means "none").
uint16_t Client::allocateTransactionId() {
    for (;;) {
        const uint16_t id = nextTransactionId_++;
        if (nextTransactionId_ == 0) nextTransactionId_ = 1;
        if (id == 0) continue;
        bool inUse = false;
        for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
            if (pending_[i].used && pending_[i].transactional && pending_[i].transactionId == id) {
                inUse = true;
                break;
            }
        }
        if (!inUse) return id;
    }
}
Client::Pending* Client::match(const Frame& response) {
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& p = pending_[i];
        if (!p.used) continue;
        if (p.transactional) {
            if (response.transactionId != p.transactionId) continue;
            // TCP Implementation Guide V1.0b, 4.4.1.3: a request sent to 0xFF went
            // to a server directly on TCP/IP, whose Unit Identifier "is not
            // significant ... and must be discarded".  Through a gateway (any
            // other value) the unit identifies the server and must match.
            if (p.unit != 0xFF && response.unit != p.unit) continue;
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
        Frame& response = request_;  // synthetic empty response
        for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
            if (!pending_[i].used) continue;
            ++stats_.transportErrors;
            lastError_ = Result::ConnectionLost;
            response.unit = pending_[i].unit;
            response.transactionId = pending_[i].transactionId;
            response.size = 0;
            complete(pending_[i], Result::ConnectionLost, response);
        }
        return;
    }
    while (Frame* responsePtr = port_.receive()) {
        Frame& response = *responsePtr;
        Pending* pending = match(response);
        if (!pending) continue;
        Result result = Result::Ok;
        lastException_ = 0;
        if (response.size == 0) {
            result = Result::BadFrame;
        } else if (response.pdu[0] & 0x80) {
            // APP V1.1b3, 7: an exception response is function code + exception
            // code, exactly two bytes.
            if (response.size != 2 || response.pdu[0] != static_cast<uint8_t>(pending->function | 0x80U)) {
                result = Result::BadFrame;
            } else {
                lastException_ = response.pdu[1];
                result = Result::ExceptionReceived;
                ++stats_.exceptions;
            }
        } else if (response.pdu[0] != pending->function) {
            result = Result::BadFrame;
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
            if (response.size != 5 || memcmp(response.pdu + 1, pending->echo + 1, 4) != 0) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::WriteCoil || pending->op == Op::WriteCoils ||
                   pending->op == Op::WriteRegs) {
            if (response.size != 5 || memcmp(response.pdu + 1, pending->echo + 1, 4) != 0) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::MaskWrite) {
            if (response.size != 7 || memcmp(response.pdu + 1, pending->echo + 1, 6) != 0) {
                result = Result::BadFrame;
            }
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
                response.pdu[1] != static_cast<uint8_t>(response.size - 2) ||   // APP 6.14
                response.pdu[2] != static_cast<uint8_t>(pending->count * 2 + 1) ||
                response.pdu[3] != 0x06) {
                result = Result::BadFrame;
            } else {
                for (uint16_t i = 0; i < pending->count; ++i) {
                    pending->words[i] = readU16(response.pdu + 4 + i * 2);
                }
            }
        } else if (pending->op == Op::WriteFile || pending->op == Op::WriteFileMulti) {
            // APP 6.15: the normal response is an echo of the request.
            if (response.pdu[0] != 0x15 || response.size != readU16(pending->echo) ||
                pduCrc(response.pdu, response.size) != readU16(pending->echo + 2)) {
                result = Result::BadFrame;
            }
        } else if (pending->op == Op::ReadFileMulti) {
            if (response.size < 4 || response.pdu[0] != 0x14 || !pending->records || !pending->words ||
                response.pdu[1] != static_cast<uint8_t>(response.size - 2)) {   // APP 6.14
                result = Result::BadFrame;
            } else {
                uint16_t offset = 2;
                uint16_t valueIndex = 0;
                for (uint8_t r = 0; r < pending->recordCount; ++r) {
                    const uint16_t words = pending->records[r].count;
                    const uint16_t expectedLength = static_cast<uint16_t>(2 * words + 1);
                    if (offset + 2 + 2 * words > response.size ||
                        response.pdu[offset] != expectedLength || response.pdu[offset + 1] != 0x06) {
                        result = Result::BadFrame;
                        break;
                    }
                    offset = static_cast<uint16_t>(offset + 2);
                    for (uint16_t i = 0; i < words; ++i) {
                        pending->words[valueIndex++] = readU16(response.pdu + offset);
                        offset = static_cast<uint16_t>(offset + 2);
                    }
                }
                if (result == Result::Ok && offset != response.size) result = Result::BadFrame;
            }
        } else if (pending->op == Op::ReadExceptionStatus) {
            if (response.size != 2 || !pending->bytes) result = Result::BadFrame;
            else pending->bytes[0] = response.pdu[1];
        } else if (pending->op == Op::Diagnostics) {
            // APP V1.1b3, 6.8.1: "the function code and sub-function codes are
            // also echoed".  Sub-functions 00, 01, 03, 0A and 14 echo the request
            // data too; 02 and 0B-12 return a value in its place.
            const uint16_t sub = readU16(pending->echo + 1);
            const bool echoesData = sub == 0x0000 || sub == 0x0001 || sub == 0x0003 ||
                                    sub == 0x000A || sub == 0x0014;
            if (response.size != 5 || !pending->aux ||
                memcmp(response.pdu + 1, pending->echo + 1, 2) != 0 ||
                (echoesData && memcmp(response.pdu + 3, pending->echo + 3, 2) != 0)) {
                result = Result::BadFrame;
            } else {
                *pending->aux = readU16(response.pdu + 3);
            }
        } else if (pending->op == Op::CommEventCounter) {
            if (response.size != 5 || !pending->aux || !pending->countOut) result = Result::BadFrame;
            else {
                *pending->aux = readU16(response.pdu + 3);
                *pending->countOut = readU16(response.pdu + 1);
            }
        } else if (pending->op == Op::CommEventLog) {
            if (response.size < 2 || !pending->bytes || !pending->countOut) result = Result::BadFrame;
            else {
                // APP V1.1b3, 6.10: the byte count covers status, event count,
                // message count (6 bytes) and the events; nothing follows them.
                const uint16_t length = response.pdu[1];
                if (length < 6 || static_cast<uint32_t>(length) + 2U != response.size ||
                    length > pending->bytesCapacity) {
                    result = Result::BadFrame;
                } else {
                    memcpy(pending->bytes, response.pdu + 2, length);
                    *pending->countOut = length;
                }
            }
        } else if (pending->op == Op::ReportServerId) {
            if (response.size < 2 || !pending->bytes || !pending->countOut) result = Result::BadFrame;
            else {
                // APP V1.1b3, 6.13: the byte count is the length of the data that
                // follows; a longer frame is not this answer.
                const uint16_t length = response.pdu[1];
                if (static_cast<uint32_t>(length) + 2U != response.size ||
                    length > pending->bytesCapacity) {
                    result = Result::BadFrame;
                } else {
                    memcpy(pending->bytes, response.pdu + 2, length);
                    *pending->countOut = length;
                }
            }
        } else if (pending->op == Op::ReadFifo) {
            if (response.size < 5 || !pending->words || !pending->countOut) result = Result::BadFrame;
            else {
                // APP V1.1b3, 6.18: "the byte count shows the quantity of bytes to
                // follow, including the queue count bytes and value register
                // bytes" -- so 2 + 2 x count, and nothing after the values.
                const uint16_t count = readU16(response.pdu + 3);
                if (count > 31 || count > pending->count ||
                    readU16(response.pdu + 1) != 2U + 2U * count ||
                    response.size != 5U + 2U * count) {
                    result = Result::BadFrame;
                } else {
                    for (uint16_t i = 0; i < count; ++i) pending->words[i] = readU16(response.pdu + 5 + i * 2);
                    *pending->countOut = count;
                }
            }
        } else if (pending->op == Op::ReadDeviceId) {
            if (response.size < 7 || !pending->bytes || !pending->countOut ||
                response.pdu[1] != 0x0E) {
                result = Result::BadFrame;
            } else {
                const uint16_t length = static_cast<uint16_t>(response.size - 7);
                if (length > pending->bytesCapacity) result = Result::BadFrame;
                else {
                    memcpy(pending->bytes, response.pdu + 7, length);
                    *pending->countOut = length;
                }
            }
        } else if (pending->op == Op::ReadDeviceIdAll) {
            if (response.size < 7 || !pending->bytes || !pending->countOut ||
                response.pdu[1] != 0x0E) {
                result = Result::BadFrame;
            } else {
                const uint8_t objects = response.pdu[6];
                uint16_t offset = 7;
                bool valid = true;
                for (uint8_t o = 0; o < objects; ++o) {
                    if (offset + 2 > response.size) { valid = false; break; }
                    const uint8_t length = response.pdu[offset + 1];
                    if (offset + 2U + length > response.size ||
                        pending->deviceLength + 2U + length > pending->bytesCapacity) {
                        valid = false;
                        break;
                    }
                    pending->bytes[pending->deviceLength++] = response.pdu[offset];
                    pending->bytes[pending->deviceLength++] = length;
                    if (length) {
                        memcpy(pending->bytes + pending->deviceLength, response.pdu + offset + 2, length);
                        pending->deviceLength = static_cast<uint16_t>(pending->deviceLength + length);
                    }
                    offset = static_cast<uint16_t>(offset + 2U + length);
                }
                if (!valid) {
                    result = Result::BadFrame;
                } else if (response.pdu[4] == 0xFF && pending->deviceReadCode != 4) {
                    // APP 6.21: with More Follows = FF the client asks next for
                    // "the value returned by the server" in Next Object Id; 0xFF
                    // is a valid (private) object id.  It must make progress: at
                    // least one object and a next id beyond the one requested, or
                    // a faulty server could keep the client asking for ever.
                    const uint8_t nextId = response.pdu[5];
                    if (objects == 0 || nextId <= pending->deviceNext) {
                        result = Result::BadFrame;
                    } else {
                        pending->deviceNext = nextId;
                        if (!restartDevicePage(*pending)) {
                            result = lastError_;
                        } else {
                            continue;  // same pending slot, next page
                        }
                    }
                } else {
                    *pending->countOut = pending->deviceLength;
                }
            }
        }
        if (result == Result::BadFrame) {
            ++stats_.badFrames;
        } else if (result == Result::Ok) {
            ++stats_.responses;
        }
        lastError_ = result;
        complete(*pending, result, response);
    }
    if (!clock_) return;
    const uint32_t now = static_cast<uint32_t>(clock_());
    Frame& response = request_;  // synthetic empty response
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Pending& pending = pending_[i];
        if (!pending.used) continue;
        const uint32_t limit = pending.timeoutMs ? pending.timeoutMs : timeoutMs_;
        if (static_cast<uint32_t>(now - pending.started) <= limit) continue;
        ++stats_.timeouts;
        lastError_ = Result::Timeout;
        response.unit = pending.unit;
        response.transactionId = pending.transactionId;
        response.size = 0;
        complete(pending, Result::Timeout, response);
        if (port_.isSerialLine()) port_.discardInput();
    }
}
}
