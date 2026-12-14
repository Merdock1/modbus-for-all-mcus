#include "Pdu.h"
#include <string.h>
namespace modbus {
namespace {
uint8_t wireException(Result code) {
    switch (code) {
        case Result::IllegalFunction: return 0x01;
        case Result::IllegalAddress: return 0x02;
        case Result::IllegalValue: return 0x03;
        case Result::ServerFailure: return 0x04;
        case Result::Busy: return 0x06;
        case Result::Acknowledge: return 0x05;
        case Result::ServerBusy: return 0x06;
        case Result::MemoryParity: return 0x08;
        case Result::GatewayPathUnavailable: return 0x0A;
        case Result::GatewayTargetFailed: return 0x0B;
        default: return 0x04;
    }
}
Result exception(Frame& frame, uint8_t fc, Result code) {
    frame.pdu[0] = static_cast<uint8_t>(fc | 0x80U);
    frame.pdu[1] = wireException(code);
    frame.size = 2;
    return code;
}
bool rangeOk(uint16_t start, uint16_t count) {
    return static_cast<uint32_t>(start) + count <= 0x10000UL;
}
#if MODBUS_ENABLE_FILE_RECORDS
bool fileOk(uint16_t file) {
    return file >= 1;  // APP §6.14: file number 1..0xFFFF
}
bool recordOk(uint16_t record) {
    return record <= 0x270F;  // APP §6.14: record number 0..9999
}
#endif
#if MODBUS_ENABLE_DIAGNOSTICS
bool validAsciiDelimiter(uint8_t value) {
    if (value == ':' || value == '\r' || value >= 0x80) return false;
    if (value >= '0' && value <= '9') return false;
    if (value >= 'A' && value <= 'F') return false;
    if (value >= 'a' && value <= 'f') return false;
    return true;
}
#endif
bool allPresent(const RegisterBank& bank, Area area, uint16_t start, uint16_t count) {
    for (uint16_t i = 0; i < count; ++i) {
        if (!bank.contains(Address{area, static_cast<uint16_t>(start + i)})) return false;
    }
    return true;
}
Result applyWrite(RegisterBank& bank, Address address, uint16_t value) {
    const Result policy = bank.checkWrite(address, value);
    if (policy != Result::Ok) return policy;
    return bank.write(address, value) ? Result::Ok : Result::ServerFailure;
}
}
Result Pdu::process(Frame& frame, RegisterBank& bank, DeviceHooks* hooks, ServerState* state) {
    (void)state;  // unused when MODBUS_ENABLE_DIAGNOSTICS is 0 (ATmega328P)
    if (frame.size < 1) return Result::NoResponse;
    const uint8_t fc = frame.pdu[0];
    if (fc == 0 || fc >= 0x80) {
        frame.size = 0;
        return Result::NoResponse;
    }
    switch (fc) {
                // FC01 Read Coils / FC02 Read Discrete Inputs (bits)
case 0x01:
        case 0x02: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            if (count < 1 || count > kMaxReadBits) return exception(frame, fc, Result::IllegalValue);
            if (!rangeOk(start, count)) return exception(frame, fc, Result::IllegalAddress);
            const Area area = (fc == 0x01) ? Area::Coil : Area::DiscreteInput;
            if (!allPresent(bank, area, start, count)) return exception(frame, fc, Result::IllegalAddress);
            const uint16_t bytes = static_cast<uint16_t>((count + 7) / 8);
            frame.pdu[1] = static_cast<uint8_t>(bytes);
            memset(frame.pdu + 2, 0, bytes);
            for (uint16_t i = 0; i < count; ++i) {
                uint16_t value = 0;
                bank.read(Address{area, static_cast<uint16_t>(start + i)}, value);
                if (value) frame.pdu[2 + (i >> 3)] |= static_cast<uint8_t>(1U << (i & 7U));
            }
            frame.size = static_cast<uint16_t>(2 + bytes);
            return Result::Ok;
        }
                // FC03 Read Holding / FC04 Read Input Registers (words)
case 0x03:
        case 0x04: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            if (count < 1 || count > kMaxReadWords) return exception(frame, fc, Result::IllegalValue);
            if (!rangeOk(start, count)) return exception(frame, fc, Result::IllegalAddress);
            const Area area = (fc == 0x03) ? Area::Holding : Area::Input;
            if (!allPresent(bank, area, start, count)) return exception(frame, fc, Result::IllegalAddress);
            frame.pdu[1] = static_cast<uint8_t>(count * 2);
            for (uint16_t i = 0; i < count; ++i) {
                uint16_t value = 0;
                bank.read(Address{area, static_cast<uint16_t>(start + i)}, value);
                writeU16(frame.pdu + 2 + (i * 2), value);
            }
            frame.size = static_cast<uint16_t>(2 + count * 2);
            return Result::Ok;
        }
                // FC05 Write Single Coil
case 0x05: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t address = readU16(frame.pdu + 1);
            const uint16_t value = readU16(frame.pdu + 3);
            if (value != 0xFF00 && value != 0x0000) return exception(frame, fc, Result::IllegalValue);
            const Result result = applyWrite(bank, coil(address), value == 0xFF00 ? 1 : 0);
            if (result != Result::Ok) return exception(frame, fc, result);
            frame.size = 5;
            return Result::Ok;
        }
                // FC06 Write Single Register
case 0x06: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const Result result = applyWrite(bank, holding(readU16(frame.pdu + 1)),
                                             readU16(frame.pdu + 3));
            if (result != Result::Ok) return exception(frame, fc, result);
            frame.size = 5;
            return Result::Ok;
        }
                // FC07 Read Exception Status
case 0x07: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            frame.pdu[1] = hooks->exceptionStatus();
            frame.size = 2;
            return Result::Ok;
        }
#if MODBUS_ENABLE_DIAGNOSTICS
                // FC08 Diagnostics: echo, restart, counters, listen-only
case 0x08: {
            if (frame.size < 5 || ((frame.size - 3) & 1U) != 0) {
                return exception(frame, fc, Result::IllegalValue);
            }
            const uint16_t sub = readU16(frame.pdu + 1);
            if (sub == 0x0000) {              // return query data: echo all words
                frame.pdu[0] = 0x08;
                return Result::Ok;
            }
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t data = readU16(frame.pdu + 3);
            if (sub == 0x0001) {              // restart communications
                if (data != 0x0000 && data != 0xFF00) {
                    return exception(frame, fc, Result::IllegalValue);
                }
                if (state) {
                    state->listenOnly = false;
                    for (uint8_t i = 0; i < 8; ++i) state->counters[i] = 0;
                    state->diagnosticRegister = 0;
                    state->eventCount = 0;
                    if (data == 0xFF00) {
                        state->eventLogLength = 0;
                    }
                    // APP V1.1b3 §6.12: the restart event 00 is added to the
                    // log in both modes (removing the rest only for FF00).
                    state->addEvent(0x00);
                }
                return Result::Ok;
            }
            if (sub == 0x0004) {              // force listen only
                if (data != 0x0000) return exception(frame, fc, Result::IllegalValue);
                if (state) {
                    state->listenOnly = true;
                    state->addEvent(0x04);
                }
                frame.size = 0;
                return Result::NoResponse;
            }
            uint16_t out = 0;
            if (sub == 0x0002) {
                if (data != 0x0000) return exception(frame, fc, Result::IllegalValue);
                out = state ? state->diagnosticRegister : 0;
            } else if (sub == 0x000A) {
                if (data != 0x0000) return exception(frame, fc, Result::IllegalValue);
                if (state) {
                    for (uint8_t i = 0; i < 8; ++i) state->counters[i] = 0;
                    state->diagnosticRegister = 0;
                    // APP V1.1b3, 6.9: "The event counter can be reset by means of
                    // the Diagnostics function (code 08), with a sub-function of
                    // Restart Communications Option (code 00 01) or Clear Counters
                    // and Diagnostic Register (code 00 0A)."
                    state->eventCount = 0;
                }
            } else if (sub >= 0x000B && sub <= 0x0012) {
                if (data != 0x0000) return exception(frame, fc, Result::IllegalValue);
                if (state) out = state->counters[static_cast<uint8_t>(sub - 0x000B)];
                else if (hooks) {
                    Result r = hooks->diagnostics(sub, 0, out);
                    if (r != Result::Ok) return exception(frame, fc, r);
                }
            } else if (sub == 0x0003) {
                if (!state || !state->isAscii || frame.pdu[4] != 0x00) {
                    return exception(frame, fc, Result::IllegalFunction);
                }
                if (!validAsciiDelimiter(frame.pdu[3])) {
                    return exception(frame, fc, Result::IllegalValue);
                }
                state->asciiDelimiter = frame.pdu[3];
                writeU16(frame.pdu + 1, sub);
                frame.pdu[3] = state->asciiDelimiter;
                frame.pdu[4] = 0x00;
                frame.size = 5;
                return Result::Ok;
            } else if (sub == 0x0014) {
                if (data != 0x0000) return exception(frame, fc, Result::IllegalValue);
                if (state) state->counters[7] = 0;
            } else {
                return exception(frame, fc, Result::IllegalFunction);
            }
            writeU16(frame.pdu + 1, sub);
            writeU16(frame.pdu + 3, out);
            frame.size = 5;
            return Result::Ok;
        }
#endif
#if MODBUS_ENABLE_DIAGNOSTICS
                // FC0B Get Comm Event Counter
case 0x0B: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            frame.pdu[0] = 0x0B;
            writeU16(frame.pdu + 1, 0x0000);
            writeU16(frame.pdu + 3, state ? state->eventCount : 0);
            frame.size = 5;
            return Result::Ok;
        }
                // FC0C Get Comm Event Log
case 0x0C: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            const uint8_t eventLength = state ? state->eventLogLength : 0;
            frame.pdu[0] = 0x0C;
            frame.pdu[1] = static_cast<uint8_t>(6 + eventLength);
            writeU16(frame.pdu + 2, 0x0000);
            writeU16(frame.pdu + 4, state ? state->eventCount : 0);
            // APP V1.1b3, 6.10: the message count "is identical to that returned by
            // the Diagnostic function (code 08), sub-function Return Bus Message
            // Count (code 11, 0B hex)".
            writeU16(frame.pdu + 6, state ? state->counters[0] : 0);
            if (eventLength) memcpy(frame.pdu + 8, state->eventLog, eventLength);
            frame.size = static_cast<uint16_t>(8 + eventLength);
            return Result::Ok;
        }
#endif
                // FC0F Write Multiple Coils
case 0x0F: {
            if (frame.size < 6) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            const uint8_t bytes = frame.pdu[5];
            const uint16_t expected = static_cast<uint16_t>((count + 7) / 8);
            if (count < 1 || count > kMaxWriteBits || bytes != expected ||
                frame.size != static_cast<uint16_t>(6 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!rangeOk(start, count)) return exception(frame, fc, Result::IllegalAddress);
            if (!allPresent(bank, Area::Coil, start, count)) return exception(frame, fc, Result::IllegalAddress);
            for (uint16_t i = 0; i < count; ++i) {
                const bool value = (frame.pdu[6 + (i >> 3)] & (1U << (i & 7U))) != 0;
                const Result result = bank.checkWrite(coil(static_cast<uint16_t>(start + i)),
                                                      value ? 1 : 0);
                if (result != Result::Ok) return exception(frame, fc, result);
            }
            for (uint16_t i = 0; i < count; ++i) {
                const bool value = (frame.pdu[6 + (i >> 3)] & (1U << (i & 7U))) != 0;
                if (!bank.write(coil(static_cast<uint16_t>(start + i)), value ? 1 : 0)) {
                    return exception(frame, fc, Result::ServerFailure);
                }
            }
            frame.size = 5;
            return Result::Ok;
        }
                // FC10 Write Multiple Registers
case 0x10: {
            if (frame.size < 6) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            const uint8_t bytes = frame.pdu[5];
            if (count < 1 || count > kMaxWriteWords || bytes != count * 2 ||
                frame.size != static_cast<uint16_t>(6 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!rangeOk(start, count)) return exception(frame, fc, Result::IllegalAddress);
            if (!allPresent(bank, Area::Holding, start, count)) return exception(frame, fc, Result::IllegalAddress);
            for (uint16_t i = 0; i < count; ++i) {
                const Result result = bank.checkWrite(holding(static_cast<uint16_t>(start + i)),
                                                      readU16(frame.pdu + 6 + i * 2));
                if (result != Result::Ok) return exception(frame, fc, result);
            }
            for (uint16_t i = 0; i < count; ++i) {
                if (!bank.write(holding(static_cast<uint16_t>(start + i)), readU16(frame.pdu + 6 + i * 2))) {
                    return exception(frame, fc, Result::ServerFailure);
                }
            }
            frame.size = 5;
            return Result::Ok;
        }
                // FC11 Report Server ID
case 0x11: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            // Write straight into the response PDU: the old implementation
            // reserved a 249-byte stack buffer on every FC11 request.
            uint16_t length = 0;
            Result result = hooks->serverId(frame.pdu + 2, static_cast<uint16_t>(kMaxPdu - 4),
                                            length);
            if (result != Result::Ok) return exception(frame, fc, result);
            if (length > kMaxPdu - 4) return exception(frame, fc, Result::ServerFailure);
            frame.pdu[2 + length] = hooks->runIndicator();
            uint16_t extra = 0;
            const uint16_t extraCapacity =
                static_cast<uint16_t>(kMaxPdu - (3 + length));
            result = hooks->additionalData(frame.pdu + 3 + length, extraCapacity, extra);
            if (result != Result::Ok) return exception(frame, fc, result);
            if (extra > extraCapacity) return exception(frame, fc, Result::ServerFailure);
            frame.pdu[1] = static_cast<uint8_t>(length + 1 + extra);
            frame.size = static_cast<uint16_t>(3 + length + extra);
            return Result::Ok;
        }
                // FC14 Read File Record
case 0x14:
#if MODBUS_ENABLE_FILE_RECORDS
        {
            if (frame.size < 3) return exception(frame, fc, Result::IllegalValue);
            const uint8_t bytes = frame.pdu[1];
            if (bytes < 7 || bytes > 245 || (bytes % 7) != 0 ||
                frame.size != static_cast<uint16_t>(2 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            const uint8_t records = static_cast<uint8_t>(bytes / 7);
            uint32_t responseSize = 2;
            for (uint8_t r = 0; r < records; ++r) {
                const uint8_t* rec = frame.pdu + 2 + r * 7;
                const uint16_t file = readU16(rec + 1);
                const uint16_t record = readU16(rec + 3);
                const uint16_t length = readU16(rec + 5);
                if (length < 1 || length > kMaxFileRecordReadWords) {
                    return exception(frame, fc, Result::IllegalValue);
                }
                // APP figure 24: a wrong reference type is answered like a wrong file or
                // record, with exception 02.
                if (rec[0] != 0x06 || !fileOk(file) || !recordOk(record)) {
                    return exception(frame, fc, Result::IllegalAddress);
                }
                responseSize += 2U + 2U * length;
                if (responseSize > kMaxPdu) return exception(frame, fc, Result::IllegalValue);
            }
            uint8_t response[kMaxPdu] = {0};
            response[0] = 0x14;
            response[1] = static_cast<uint8_t>(responseSize - 2);
            uint16_t offset = 2;
            for (uint8_t r = 0; r < records; ++r) {
                const uint8_t* rec = frame.pdu + 2 + r * 7;
                const uint16_t file = readU16(rec + 1);
                const uint16_t record = readU16(rec + 3);
                const uint16_t length = readU16(rec + 5);
                uint16_t words[kMaxFileRecordReadWords];
                Result result = hooks->readFile(file, record, length, words);
                if (result != Result::Ok) return exception(frame, fc, result);
                response[offset++] = static_cast<uint8_t>(2U * length + 1U);
                response[offset++] = 0x06;
                for (uint16_t i = 0; i < length; ++i) {
                    writeU16(response + offset, words[i]);
                    offset += 2;
                }
            }
            memcpy(frame.pdu, response, responseSize);
            frame.size = static_cast<uint16_t>(responseSize);
            return Result::Ok;
        }
#else
            return exception(frame, fc, Result::IllegalFunction);
#endif
                // FC15 Write File Record
case 0x15:
#if MODBUS_ENABLE_FILE_RECORDS
        {
            if (frame.size < 3) return exception(frame, fc, Result::IllegalValue);
            const uint8_t bytes = frame.pdu[1];
            if (bytes < 9 || bytes > kMaxFc15Bytes || frame.size != static_cast<uint16_t>(2 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            uint16_t offset = 2;
            const uint16_t end = static_cast<uint16_t>(frame.size);
            // First pass: validate every sub-request without side effects.
            // A rejected request must not leave earlier file records written.
            while (offset < end) {
                if (end - offset < 7) return exception(frame, fc, Result::IllegalValue);
                const uint8_t* rec = frame.pdu + offset;
                const uint16_t file = readU16(rec + 1);
                const uint16_t record = readU16(rec + 3);
                const uint16_t length = readU16(rec + 5);
                if (length < 1 || length > kMaxFileRecordWriteWords ||
                    (end - offset) < static_cast<uint16_t>(7 + 2 * length)) {
                    return exception(frame, fc, Result::IllegalValue);
                }
                // APP figure 25: same rule as the read, exception 02.
                if (rec[0] != 0x06 || !fileOk(file) || !recordOk(record)) {
                    return exception(frame, fc, Result::IllegalAddress);
                }
                offset = static_cast<uint16_t>(offset + 7 + 2 * length);
            }
            // Second pass: apply.  The specification does not require a
            // transaction across sub-requests; a backend failure can leave
            // earlier sub-requests written.
            offset = 2;
            while (offset < end) {
                const uint8_t* rec = frame.pdu + offset;
                const uint16_t file = readU16(rec + 1);
                const uint16_t record = readU16(rec + 3);
                const uint16_t length = readU16(rec + 5);
                uint16_t words[kMaxFileRecordWriteWords];
                for (uint16_t i = 0; i < length; ++i) words[i] = readU16(rec + 7 + i * 2);
                Result result = hooks->writeFile(file, record, length, words);
                if (result != Result::Ok) return exception(frame, fc, result);
                offset = static_cast<uint16_t>(offset + 7 + 2 * length);
            }
            frame.size = static_cast<uint16_t>(2 + bytes);
            return Result::Ok;
        }
#else
            return exception(frame, fc, Result::IllegalFunction);
#endif
                // FC16 Mask Write Register
case 0x16: {
            if (frame.size != 7) return exception(frame, fc, Result::IllegalValue);
            const uint16_t address = readU16(frame.pdu + 1);
            const uint16_t andMask = readU16(frame.pdu + 3);
            const uint16_t orMask = readU16(frame.pdu + 5);
            uint16_t value = 0;
            if (!bank.read(holding(address), value)) return exception(frame, fc, Result::IllegalAddress);
            value = static_cast<uint16_t>((value & andMask) | (orMask & static_cast<uint16_t>(~andMask)));
            const Result result = applyWrite(bank, holding(address), value);
            if (result != Result::Ok) return exception(frame, fc, result);
            frame.size = 7;
            return Result::Ok;
        }
                // FC17 Read/Write Multiple Registers
case 0x17: {
            if (frame.size < 10) return exception(frame, fc, Result::IllegalValue);
            const uint16_t readStart = readU16(frame.pdu + 1);
            const uint16_t readCount = readU16(frame.pdu + 3);
            const uint16_t writeStart = readU16(frame.pdu + 5);
            const uint16_t writeCount = readU16(frame.pdu + 7);
            const uint8_t bytes = frame.pdu[9];
            if (readCount < 1 || readCount > kMaxReadWords || writeCount < 1 ||
                writeCount > kMaxFc17WriteWords || bytes != writeCount * 2 ||
                frame.size != static_cast<uint16_t>(10 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!rangeOk(readStart, readCount) || !rangeOk(writeStart, writeCount)) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            if (!allPresent(bank, Area::Holding, writeStart, writeCount) ||
                !allPresent(bank, Area::Holding, readStart, readCount)) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            for (uint16_t i = 0; i < writeCount; ++i) {
                const Result result = bank.checkWrite(holding(static_cast<uint16_t>(writeStart + i)),
                                                      readU16(frame.pdu + 10 + i * 2));
                if (result != Result::Ok) return exception(frame, fc, result);
            }
            for (uint16_t i = 0; i < writeCount; ++i) {
                if (!bank.write(holding(static_cast<uint16_t>(writeStart + i)),
                                readU16(frame.pdu + 10 + i * 2))) {
                    return exception(frame, fc, Result::ServerFailure);
                }
            }
            frame.pdu[0] = 0x17;
            frame.pdu[1] = static_cast<uint8_t>(readCount * 2);
            for (uint16_t i = 0; i < readCount; ++i) {
                uint16_t value = 0;
                bank.read(holding(static_cast<uint16_t>(readStart + i)), value);
                writeU16(frame.pdu + 2 + i * 2, value);
            }
            frame.size = static_cast<uint16_t>(2 + readCount * 2);
            return Result::Ok;
        }
                // FC18 Read FIFO Queue
case 0x18: {
            if (frame.size != 3) return exception(frame, fc, Result::IllegalValue);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            uint16_t values[31];
            uint16_t count = 31;
            Result result = hooks->readFifo(readU16(frame.pdu + 1), values, count);
            if (result != Result::Ok) return exception(frame, fc, result);
            if (count > 31) return exception(frame, fc, Result::IllegalValue);
            const uint16_t byteCount = static_cast<uint16_t>(2 + count * 2);
            writeU16(frame.pdu + 1, byteCount);
            writeU16(frame.pdu + 3, count);
            for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 5 + i * 2, values[i]);
            frame.size = static_cast<uint16_t>(5 + count * 2);
            return Result::Ok;
        }
                // FC2B/0x0E Read Device Identification (APP §6.21)
case 0x2B:
#if MODBUS_ENABLE_DEVICE_ID
        {
            if (frame.size != 4 || frame.pdu[1] != 0x0E) return exception(frame, fc, Result::IllegalFunction);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            const uint8_t readCode = frame.pdu[2];
            const uint8_t requested = frame.pdu[3];
            if (readCode < 1 || readCode > 4) return exception(frame, fc, Result::IllegalValue);
            // APP §6.21: conformity is a device property, not a function of
            // the read code.  Reporting 0x82 for one request and 0x83 for the
            // next made the same device look like two different devices.
            const uint8_t conformity = hooks->deviceIdConformity();
            uint8_t first = 0;
            uint8_t last = 0;
            if (readCode == 4) {
                first = last = requested;
            } else {
                // APP §6.21: a device asked for a level above its conformity
                // level answers at its actual level.
                const uint8_t level = static_cast<uint8_t>(conformity & 0x7F);
                const uint8_t code = (level >= 1 && level < readCode) ? level : readCode;
                last = code == 1 ? 0x02 : (code == 2 ? 0x06 : 0xFF);
                // APP §6.21: an Object Id that matches no known object restarts
                // the stream at object 0.
                const char* start = requested <= last ? hooks->deviceId(requested) : nullptr;
                first = (start && start[0] != '\0') ? requested : 0;
            }
            frame.pdu[0] = 0x2B;
            frame.pdu[1] = 0x0E;
            frame.pdu[2] = readCode;
            frame.pdu[3] = conformity;  // stream + individual access
            frame.pdu[4] = 0x00;
            frame.pdu[5] = 0x00;
            uint8_t objects = 0;
            uint16_t offset = 7;
            uint8_t next = 0;
            bool more = false;
            bool tooLong = false;
            for (uint16_t id = first; id <= last; ++id) {
                if (id > 0xFF) break;
                const char* value = hooks->deviceId(static_cast<uint8_t>(id));
                const uint16_t length = value ? static_cast<uint16_t>(strlen(value)) : 0;
                if (value && length > 0 && length <= 255) {
                    // An object longer than one PDU can never be returned in a
                    // single response.  Skip it instead of announcing a next
                    // page that would immediately fail with exception 02 and
                    // hide every later object.
                    if (length > static_cast<uint16_t>(kMaxPdu - 9)) {
                        tooLong = true;
                        continue;
                    }
                    if (offset + 2 + length > kMaxPdu) {
                        next = static_cast<uint8_t>(id);
                        more = true;
                        break;
                    }
                    frame.pdu[offset++] = static_cast<uint8_t>(id);
                    frame.pdu[offset++] = static_cast<uint8_t>(length);
                    memcpy(frame.pdu + offset, value, length);
                    offset = static_cast<uint16_t>(offset + length);
                    ++objects;
                }
                if (readCode == 4) break;
            }
            if (objects == 0) {
                return exception(frame, fc, tooLong ? Result::ServerFailure
                                                    : Result::IllegalAddress);
            }
            frame.pdu[4] = more ? 0xFF : 0x00;  // more follows
            frame.pdu[5] = more ? next : 0x00;
            frame.pdu[6] = objects;
            frame.size = offset;
            return Result::Ok;
        }
#else
            return exception(frame, fc, Result::IllegalFunction);
#endif
        default:
            return exception(frame, fc, Result::IllegalFunction);
    }
}
}
