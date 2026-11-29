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
}
Result Pdu::process(Frame& frame, RegisterBank& bank) {
    if (frame.size < 1) return Result::NoResponse;
    const uint8_t fc = frame.pdu[0];
    switch (fc) {
        case 0x01:
        case 0x02: {
            if (frame.size != 5) return exception(frame, fc, Result::IllegalValue);
            const uint16_t start = readU16(frame.pdu + 1);
            const uint16_t count = readU16(frame.pdu + 3);
            if (count < 1 || count > kMaxReadBits || !rangeOk(start, count)) return exception(frame, fc, Result::IllegalValue);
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
            if (count < 1 || count > kMaxReadWords || !rangeOk(start, count)) return exception(frame, fc, Result::IllegalValue);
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
            if (!allPresent(bank, Area::Holding, start, count)) return exception(frame, fc, Result::IllegalAddress);
            for (uint16_t i = 0; i < count; ++i) {
                bank.write(holding(static_cast<uint16_t>(start + i)), readU16(frame.pdu + 6 + i * 2));
            }
            frame.size = 5;
            return Result::Ok;
        }
        default:
            return exception(frame, fc, Result::IllegalFunction);
    }
}
}
