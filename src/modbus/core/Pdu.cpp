#include "Pdu.h"
#include <string.h>
namespace modbus {
namespace {
Result exception(Frame& frame, uint8_t fc, Result code) {
    frame.pdu[0] = static_cast<uint8_t>(fc | 0x80);
    frame.pdu[1] = static_cast<uint8_t>(code);
    frame.size = 2;
    return code;
}
bool rangeOk(uint16_t start, uint16_t count) {
    return static_cast<uint32_t>(start) + count <= 0x10000UL;
}
bool allPresent(const RegisterBank& bank, Area area, uint16_t start, uint16_t count) {
    for (uint16_t i = 0; i < count; ++i) {
        if (!bank.contains(Address{area, static_cast<uint16_t>(start + i)})) return false;
    }
    return true;
}
Result readBankWords(const RegisterBank& bank, Area area, uint16_t start, uint16_t count, uint16_t* words) {
    for (uint16_t i = 0; i < count; ++i) {
        if (!bank.read(Address{area, static_cast<uint16_t>(start + i)}, words[i])) return Result::IllegalAddress;
    }
    return Result::Ok;
}
Result writeBankWords(RegisterBank& bank, Area area, uint16_t start, uint16_t count, const uint16_t* words) {
    for (uint16_t i = 0; i < count; ++i) {
        if (!bank.write(Address{area, static_cast<uint16_t>(start + i)}, words[i])) return Result::IllegalAddress;
    }
    return Result::Ok;
}
}
Result Pdu::process(Frame& frame, RegisterBank& bank, DeviceHooks* hooks) {
    if (frame.size < 1) return Result::NoResponse;
    const uint8_t fc = frame.pdu[0];
    switch (fc) {
        case 0x01:
        case 0x02: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            if (count < 1 || count > kMaxReadBits || !rangeOk(start, count)) {
                return exception(frame, fc, Result::IllegalValue);
            }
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
        case 0x03:
        case 0x04: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            if (count < 1 || count > kMaxReadWords || !rangeOk(start, count)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            const Area area = (fc == 0x03) ? Area::Holding : Area::Input;
            uint16_t words[kMaxReadWords];
            if (readBankWords(bank, area, start, count, words) != Result::Ok) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            frame.pdu[1] = static_cast<uint8_t>(count * 2);
            for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 2 + (i * 2), words[i]);
            frame.size = static_cast<uint16_t>(2 + count * 2);
            return Result::Ok;
        }
        case 0x05: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t address = readU16(frame.pdu + 1);
            const uint16_t value = readU16(frame.pdu + 3);
            if (value != 0xFF00 && value != 0x0000) return exception(frame, fc, Result::IllegalValue);
            if (!bank.write(coil(address), value == 0xFF00 ? 1 : 0)) return exception(frame, fc, Result::IllegalAddress);
            frame.size = 5;
            return Result::Ok;
        }
        case 0x06: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            if (!bank.write(holding(readU16(frame.pdu + 1)), readU16(frame.pdu + 3))) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            frame.size = 5;
            return Result::Ok;
        }
        case 0x07: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            frame.pdu[1] = hooks ? hooks->exceptionStatus() : 0;
            frame.size = 2;
            return Result::Ok;
        }
        case 0x08: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t sub = readU16(frame.pdu + 1);
            const uint16_t data = readU16(frame.pdu + 3);
            if (sub == 0x0004) {  // force listen only: no response
                frame.size = 0;
                return Result::NoResponse;
            }
            uint16_t out = data;
            Result result = Result::Ok;
            if (sub == 0x0000 || sub == 0x0001) {
                out = data;  // echo
            } else if (sub == 0x000A) {
                out = 0;
                if (hooks) result = hooks->diagnostics(sub, data, out);
            } else if (sub >= 0x000B && sub <= 0x0012) {
                out = 0;
                if (hooks) result = hooks->diagnostics(sub, data, out);
            } else {
                return exception(frame, fc, Result::IllegalFunction);
            }
            if (result != Result::Ok) return exception(frame, fc, result);
            writeU16(frame.pdu + 1, sub);
            writeU16(frame.pdu + 3, out);
            frame.size = 5;
            return Result::Ok;
        }
        case 0x0B:
        case 0x0C:
            return exception(frame, fc, Result::IllegalFunction);  // serial-line only, optional
        case 0x0F: {
            if (frame.size < 6) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            const uint8_t bytes = frame.pdu[5];
            const uint16_t expected = static_cast<uint16_t>((count + 7) / 8);
            if (count < 1 || count > kMaxWriteBits || !rangeOk(start, count) ||
                bytes != expected || frame.size != static_cast<uint16_t>(6 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!allPresent(bank, Area::Coil, start, count)) return exception(frame, fc, Result::IllegalAddress);
            for (uint16_t i = 0; i < count; ++i) {
                const bool value = (frame.pdu[6 + (i >> 3)] & (1U << (i & 7U))) != 0;
                bank.write(coil(static_cast<uint16_t>(start + i)), value ? 1 : 0);
            }
            frame.size = 5;
            return Result::Ok;
        }
        case 0x10: {
            if (frame.size < 6) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            const uint8_t bytes = frame.pdu[5];
            if (count < 1 || count > kMaxWriteWords || !rangeOk(start, count) ||
                bytes != count * 2 || frame.size != static_cast<uint16_t>(6 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            uint16_t words[kMaxWriteWords];
            for (uint16_t i = 0; i < count; ++i) words[i] = readU16(frame.pdu + 6 + i * 2);
            if (writeBankWords(bank, Area::Holding, start, count, words) != Result::Ok) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            frame.size = 5;
            return Result::Ok;
        }
        case 0x11: {
            if (frame.size != 1) return exception(frame, fc, Result::IllegalValue);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            uint8_t data[kMaxPdu - 4] = {0};
            uint16_t length = 0;
            Result result = hooks->serverId(data, length);
            if (result != Result::Ok) return exception(frame, fc, result);
            if (length > kMaxPdu - 4) return exception(frame, fc, Result::ServerFailure);
            frame.pdu[1] = static_cast<uint8_t>(length + 1);
            if (length) memcpy(frame.pdu + 2, data, length);
            frame.pdu[2 + length] = 0xFF;  // run indicator
            frame.size = static_cast<uint16_t>(3 + length);
            return Result::Ok;
        }
        case 0x14: {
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
                const uint16_t length = readU16(rec + 5);
                if (rec[0] != 0x06 || length < 1 || length > kMaxReadWords) {
                    return exception(frame, fc, Result::IllegalValue);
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
                uint16_t words[kMaxReadWords];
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
        case 0x15: {
            if (frame.size < 3) return exception(frame, fc, Result::IllegalValue);
            const uint8_t bytes = frame.pdu[1];
            if (bytes < 9 || bytes > 245 || frame.size != static_cast<uint16_t>(2 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            uint16_t offset = 2;
            const uint16_t end = static_cast<uint16_t>(frame.size);
            while (offset < end) {
                if (end - offset < 7) return exception(frame, fc, Result::IllegalValue);
                const uint8_t* rec = frame.pdu + offset;
                const uint16_t length = readU16(rec + 5);
                if (rec[0] != 0x06 || length < 1 || length > kMaxReadWords ||
                    (end - offset) < static_cast<uint16_t>(7 + 2 * length)) {
                    return exception(frame, fc, Result::IllegalValue);
                }
                uint16_t words[kMaxReadWords];
                for (uint16_t i = 0; i < length; ++i) words[i] = readU16(rec + 7 + i * 2);
                Result result = hooks->writeFile(readU16(rec + 1), readU16(rec + 3), length, words);
                if (result != Result::Ok) return exception(frame, fc, result);
                offset = static_cast<uint16_t>(offset + 7 + 2 * length);
            }
            frame.size = static_cast<uint16_t>(2 + bytes);
            return Result::Ok;
        }
        case 0x16: {
            if (frame.size != 7) return exception(frame, fc, Result::IllegalValue);
            const uint16_t address = readU16(frame.pdu + 1);
            const uint16_t andMask = readU16(frame.pdu + 3);
            const uint16_t orMask = readU16(frame.pdu + 5);
            uint16_t value = 0;
            if (!bank.read(holding(address), value)) return exception(frame, fc, Result::IllegalAddress);
            value = static_cast<uint16_t>((value & andMask) | (orMask & static_cast<uint16_t>(~andMask)));
            if (!bank.write(holding(address), value)) return exception(frame, fc, Result::IllegalAddress);
            frame.size = 7;
            return Result::Ok;
        }
        case 0x17: {
            if (frame.size < 10) return exception(frame, fc, Result::IllegalValue);
            const uint16_t readStart = readU16(frame.pdu + 1);
            const uint16_t readCount = readU16(frame.pdu + 3);
            const uint16_t writeStart = readU16(frame.pdu + 5);
            const uint16_t writeCount = readU16(frame.pdu + 7);
            const uint8_t bytes = frame.pdu[9];
            if (readCount < 1 || readCount > kMaxReadWords || writeCount < 1 ||
                writeCount > kMaxWriteWords || !rangeOk(readStart, readCount) ||
                !rangeOk(writeStart, writeCount) || bytes != writeCount * 2 ||
                frame.size != static_cast<uint16_t>(10 + bytes)) {
                return exception(frame, fc, Result::IllegalValue);
            }
            uint16_t words[kMaxWriteWords];
            for (uint16_t i = 0; i < writeCount; ++i) words[i] = readU16(frame.pdu + 10 + i * 2);
            if (writeBankWords(bank, Area::Holding, writeStart, writeCount, words) != Result::Ok) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            uint16_t readWords[kMaxReadWords];
            if (readBankWords(bank, Area::Holding, readStart, readCount, readWords) != Result::Ok) {
                return exception(frame, fc, Result::IllegalAddress);
            }
            frame.pdu[0] = 0x17;
            frame.pdu[1] = static_cast<uint8_t>(readCount * 2);
            for (uint16_t i = 0; i < readCount; ++i) writeU16(frame.pdu + 2 + i * 2, readWords[i]);
            frame.size = static_cast<uint16_t>(2 + readCount * 2);
            return Result::Ok;
        }
        case 0x18: {
            if (frame.size != 3) return exception(frame, fc, Result::IllegalValue);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            uint16_t values[32];
            uint16_t count = 32;
            Result result = hooks->readFifo(readU16(frame.pdu + 1), values, count);
            if (result != Result::Ok) return exception(frame, fc, result);
            if (count > 31) count = 31;
            frame.pdu[1] = static_cast<uint8_t>(2 + count * 2);
            writeU16(frame.pdu + 2, count);
            for (uint16_t i = 0; i < count; ++i) writeU16(frame.pdu + 4 + i * 2, values[i]);
            frame.size = static_cast<uint16_t>(4 + count * 2);
            return Result::Ok;
        }
        case 0x2B: {
            if (frame.size != 4 || frame.pdu[1] != 0x0E) return exception(frame, fc, Result::IllegalFunction);
            if (!hooks) return exception(frame, fc, Result::IllegalFunction);
            const uint8_t readCode = frame.pdu[2];
            const uint8_t requested = frame.pdu[3];
            if (readCode < 1 || readCode > 4) return exception(frame, fc, Result::IllegalValue);
            uint8_t first = 0;
            uint8_t last = 6;
            if (readCode == 1) last = 2;
            else if (readCode == 2) last = 4;
            else if (readCode == 4) first = last = requested;
            uint8_t response[kMaxPdu] = {0};
            response[0] = 0x2B;
            response[1] = 0x0E;
            response[2] = readCode;
            response[3] = 0x01;  // conformity level
            response[4] = 0x00;  // more follows
            response[5] = 0x00;  // next object id
            uint8_t objects = 0;
            uint16_t offset = 7;
            for (uint8_t id = first; id <= last; ++id) {
                const char* value = hooks->deviceId(id);
                if (!value) continue;
                const uint16_t length = static_cast<uint16_t>(strlen(value));
                if (length == 0 || offset + 2 + length > kMaxPdu) continue;
                response[offset++] = id;
                response[offset++] = static_cast<uint8_t>(length);
                memcpy(response + offset, value, length);
                offset = static_cast<uint16_t>(offset + length);
                ++objects;
            }
            if (objects == 0) return exception(frame, fc, Result::IllegalAddress);
            response[6] = objects;
            memcpy(frame.pdu, response, offset);
            frame.size = offset;
            return Result::Ok;
        }
        default:
            return exception(frame, fc, Result::IllegalFunction);
    }
}
}
