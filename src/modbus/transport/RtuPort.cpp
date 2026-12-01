#include "RtuPort.h"
namespace modbus {
RtuPort::RtuPort(Stream& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), dePin_(dePin), deDirect_(deDirect), baud_(baud), interFrameUs_(1750) {
    setBaudrate(baud);
}
void RtuPort::setBaudrate(uint32_t baud) {
    baud_ = baud ? baud : 9600;
    interFrameUs_ = (baud_ > 19200) ? 1750UL : (38500000UL / baud_);
}
bool RtuPort::begin() {
    if (dePin_ >= 0) {
        pinMode(static_cast<uint8_t>(dePin_), OUTPUT);
        digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? LOW : HIGH);
    }
    rxLen_ = 0;
    hasPending_ = false;
    resetStats();
    return true;
}
uint16_t RtuPort::crc16(uint8_t address, const uint8_t* data, uint16_t length) const {
    uint16_t crc = 0xFFFF;
    crc ^= address;
    for (uint8_t i = 0; i < 8; ++i) {
        crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001U) : static_cast<uint16_t>(crc >> 1);
    }
    for (uint16_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001U) : static_cast<uint16_t>(crc >> 1);
        }
    }
    return crc;
}
bool RtuPort::receive(Frame& frame) {
    if (!hasPending_) return false;
    frame = pending_;
    hasPending_ = false;
    return true;
}
void RtuPort::parse() {
    if (rxLen_ < 4 || rxLen_ > kMaxRtuAdu) {
        ++stats_.framingErrors;
        return;
    }
    const uint8_t address = rx_[0];
    const uint16_t received = static_cast<uint16_t>(rx_[rxLen_ - 2]) |
                              static_cast<uint16_t>(static_cast<uint16_t>(rx_[rxLen_ - 1]) << 8);
    const uint16_t computed = crc16(address, rx_ + 1, static_cast<uint16_t>(rxLen_ - 3));
    if (received != computed) {
        ++stats_.crcErrors;
        return;
    }
    const uint16_t pduSize = static_cast<uint16_t>(rxLen_ - 3);
    if (pduSize < 1 || pduSize > kMaxPdu) {
        ++stats_.framingErrors;
        return;
    }
    if (hasPending_) {
        ++stats_.framingErrors;
        return;
    }
    pending_.unit = address;
    pending_.size = pduSize;
    pending_.broadcast = (address == 0);
    pending_.response = false;
    memcpy(pending_.pdu, rx_ + 1, pduSize);
    hasPending_ = true;
    ++stats_.rxFrames;
}
void RtuPort::task() {
    if (!stream_.available() && rxLen_ == 0) return;
    while (stream_.available() > 0) {
        const int value = stream_.read();
        if (value < 0) break;
        if (rxLen_ >= kMaxRtuAdu) {
            rxLen_ = 0;
            ++stats_.framingErrors;
            ++stats_.overrunErrors;
            while (stream_.available() > 0) stream_.read();
            return;
        }
        rx_[rxLen_++] = static_cast<uint8_t>(value);
        ++stats_.rxBytes;
        lastByteUs_ = static_cast<uint32_t>(micros());
    }
    if (rxLen_ > 0 && (micros() - lastByteUs_) >= interFrameUs_) {
        parse();
        rxLen_ = 0;
    }
}
bool RtuPort::send(const Frame& frame) {
    if (frame.size < 1 || frame.size > kMaxPdu) return false;
    const uint8_t address = frame.unit;
    const uint16_t crc = crc16(address, frame.pdu, frame.size);
    if (dePin_ >= 0) digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? HIGH : LOW);
    if (dePin_ >= 0) delayMicroseconds(50);
    bool ok = stream_.write(address) == 1;
    if (ok) ok = stream_.write(frame.pdu, frame.size) == frame.size;
    if (ok) ok = stream_.write(static_cast<uint8_t>(crc & 0xFF)) == 1;
    if (ok) ok = stream_.write(static_cast<uint8_t>(crc >> 8)) == 1;
    stream_.flush();
    if (dePin_ >= 0) {
        delayMicroseconds(50);
        digitalWrite(static_cast<uint8_t>(dePin_), deDirect_ ? LOW : HIGH);
    }
    if (ok) {
        ++stats_.txFrames;
        stats_.txBytes += static_cast<uint32_t>(frame.size) + 3U;
    }
    return ok;
}
}
