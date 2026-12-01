#include "AsciiPort.h"
namespace modbus {
AsciiPort::AsciiPort(Stream& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), dePin_(dePin), deDirect_(deDirect), timeoutMs_(1000) {
    (void)baud;
}
uint8_t AsciiPort::lrc(const uint8_t* data, uint16_t length) {
    uint8_t sum = 0;
    for (uint16_t i = 0; i < length; ++i) sum = static_cast<uint8_t>(sum + data[i]);
    return static_cast<uint8_t>(-sum);
}
int8_t AsciiPort::hexValue(char c) {
    if (c >= '0' && c <= '9') return static_cast<int8_t>(c - '0');
    if (c >= 'A' && c <= 'F') return static_cast<int8_t>(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return static_cast<int8_t>(c - 'a' + 10);
    return -1;
}
void AsciiPort::writeHex(Stream& stream, uint8_t value) {
    static const char digits[] = "0123456789ABCDEF";
    stream.write(static_cast<uint8_t>(digits[value >> 4]));
    stream.write(static_cast<uint8_t>(digits[value & 0x0F]));
}
bool AsciiPort::begin() {
    if (dePin_ >= 0) {
        pinMode(static_cast<uint8_t>(dePin_), OUTPUT);
        digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? LOW : HIGH);
    }
    rxLength_ = 0;
    hasPending_ = false;
    lastCharMs_ = millis();
    resetStats();
    return true;
}
void AsciiPort::parse() {
    if ((rxLength_ & 1U) != 0 || rxLength_ < 6 || rxLength_ > 512) {
        ++stats_.framingErrors;
        return;
    }
    const uint16_t bytes = static_cast<uint16_t>(rxLength_ / 2);
    if (bytes < 3 || bytes > 256) {
        ++stats_.framingErrors;
        return;
    }
    for (uint16_t i = 0; i < bytes; ++i) {
        const int8_t hi = hexValue(rx_[i * 2]);
        const int8_t lo = hexValue(rx_[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            ++stats_.framingErrors;
            return;
        }
        decoded_[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    if (lrc(decoded_, bytes) != 0) {
        ++stats_.crcErrors;  // LRC error
        return;
    }
    if (hasPending_) {
        ++stats_.framingErrors;
        return;
    }
    pending_.unit = decoded_[0];
    pending_.size = static_cast<uint16_t>(bytes - 2);
    pending_.broadcast = (decoded_[0] == 0);
    pending_.response = false;
    memcpy(pending_.pdu, decoded_ + 1, pending_.size);
    hasPending_ = true;
    ++stats_.rxFrames;
}
bool AsciiPort::receive(Frame& frame) {
    if (!hasPending_) return false;
    frame = pending_;
    hasPending_ = false;
    return true;
}
void AsciiPort::task() {
    while (stream_.available() > 0) {
        const int value = stream_.read();
        if (value < 0) break;
        const char c = static_cast<char>(value);
        ++stats_.rxBytes;
        lastCharMs_ = millis();
        if (static_cast<uint8_t>(c) == delimiter_) {
            rxLength_ = 0;
        } else if (c == '\n') {
            parse();
            rxLength_ = 0;
        } else if (c == '\r') {
            continue;
        } else if (rxLength_ < sizeof(rx_)) {
            rx_[rxLength_++] = c;
        } else {
            rxLength_ = 0;
            ++stats_.framingErrors;
        }
    }
    if (rxLength_ > 0 && static_cast<uint32_t>(millis() - lastCharMs_) > timeoutMs_) {
        rxLength_ = 0;
        ++stats_.timeouts;
    }
}
bool AsciiPort::send(const Frame& frame) {
    if (frame.size < 1 || frame.size > kMaxPdu) return false;
    uint8_t sum = frame.unit;
    for (uint16_t i = 0; i < frame.size; ++i) sum = static_cast<uint8_t>(sum + frame.pdu[i]);
    const uint8_t check = static_cast<uint8_t>(-sum);
    if (dePin_ >= 0) digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? HIGH : LOW);
    if (dePin_ >= 0) delayMicroseconds(50);
    bool ok = stream_.write(delimiter_) == 1;
    if (ok) { writeHex(stream_, frame.unit); }
    if (ok) {
        for (uint16_t i = 0; i < frame.size; ++i) writeHex(stream_, frame.pdu[i]);
    }
    if (ok) writeHex(stream_, check);
    if (ok) ok = stream_.write(static_cast<uint8_t>('\r')) == 1;
    if (ok) ok = stream_.write(static_cast<uint8_t>('\n')) == 1;
    stream_.flush();
    if (dePin_ >= 0) {
        delayMicroseconds(50);
        digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? LOW : HIGH);
    }
    if (ok) {
        ++stats_.txFrames;
        stats_.txBytes += static_cast<uint32_t>(frame.size) * 2U + 5U;
    }
    return ok;
}
}
