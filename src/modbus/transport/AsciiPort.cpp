#include "AsciiPort.h"
namespace modbus {
AsciiPort::AsciiPort(Stream& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), dePin_(dePin), deDirect_(deDirect), timeoutMs_(1000) {
    (void)baud;
}
AsciiPort::AsciiPort(Stream& stream, int16_t dePin, DePolarity polarity, uint32_t baud)
    : AsciiPort(stream, dePin, polarity == DePolarity::ActiveHigh, baud) {}
#if defined(ARDUINO)
AsciiPort::AsciiPort(HardwareSerial& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), hardware_(&stream), dePin_(dePin), deDirect_(deDirect),
      timeoutMs_(1000) {
    (void)baud;
}
AsciiPort::AsciiPort(HardwareSerial& stream, int16_t dePin, DePolarity polarity,
                     uint32_t baud)
    : AsciiPort(stream, dePin, polarity == DePolarity::ActiveHigh, baud) {}
#endif
bool AsciiPort::configureSerial(uint32_t baud, uint32_t config) {
#if defined(ARDUINO)
    if (!hardware_) return false;
#if defined(ESP8266)
    hardware_->begin(baud, static_cast<SerialConfig>(static_cast<uint8_t>(config)));
#else
    hardware_->begin(baud, config);
#endif
    return true;
#else
    (void)baud;
    (void)config;
    return false;
#endif
}
void AsciiPort::discardInput() {
    while (stream_.available() > 0) stream_.read();
    hasFrame_ = false;
    inFrame_ = false;
    resetFrame();
    lastCharMs_ = static_cast<uint32_t>(millis());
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
bool AsciiPort::writeHex(Stream& stream, uint8_t value) {
    // SL 2.5.2.1: each byte is two characters; both must go out.
    static const char digits[] = "0123456789ABCDEF";
    if (stream.write(static_cast<uint8_t>(digits[value >> 4])) != 1) return false;
    return stream.write(static_cast<uint8_t>(digits[value & 0x0F])) == 1;
}
void AsciiPort::resetFrame() {
    decodedCount_ = 0;
    highNibble_ = false;
    nibble_ = 0;
    lrcInTrailing_ = false;
    trailingLrc_ = 0;
    crPending_ = false;
    frame_.size = 0;
}
void AsciiPort::driveDriverLines(bool transmit) {
    if (dePin_ >= 0) {
        digitalWrite(static_cast<uint8_t>(dePin_), (transmit == deDirect_) ? HIGH : LOW);
    }
    if (rePin_ >= 0) {
        // MAX485 /RE is active low, so it sits on the same level as DE.
        digitalWrite(static_cast<uint8_t>(rePin_), (transmit == reDirect_) ? LOW : HIGH);
    }
}

bool AsciiPort::begin() {
    // UART pins are left to the peripheral; see the note in RtuPort::begin().
    if (dePin_ >= 0) pinMode(static_cast<uint8_t>(dePin_), OUTPUT);
    if (rePin_ >= 0) pinMode(static_cast<uint8_t>(rePin_), OUTPUT);
    driveDriverLines(false);
    hasFrame_ = false;
    inFrame_ = false;
    crPending_ = false;
    resetFrame();
    lastCharMs_ = static_cast<uint32_t>(millis());
    resetStats();
    return true;
}
void AsciiPort::consumeByte(uint8_t value) {
    if (!inFrame_) return;
    if (decodedCount_ == 0) {
        frame_.unit = value;
        ++decodedCount_;
        return;
    }
    if (decodedCount_ <= kMaxPdu) {
        frame_.pdu[decodedCount_ - 1] = value;
        ++decodedCount_;
        return;
    }
    if (decodedCount_ == (kMaxPdu + 1)) {
        // Address + 253-byte PDU: the LRC would not fit in pdu[253].
        trailingLrc_ = value;
        lrcInTrailing_ = true;
        ++decodedCount_;
        return;
    }
    ++stats_.framingErrors;
    ++stats_.overrunErrors;
    inFrame_ = false;
    resetFrame();
}
void AsciiPort::finishFrame() {
    if (!inFrame_) return;
    inFrame_ = false;
    const uint16_t total = decodedCount_;
    const bool trailingLrc = lrcInTrailing_;
    const uint8_t trailingValue = trailingLrc_;
    // MODBUS over Serial Line V1.02, 2.5.2: every byte is two hexadecimal
    // characters, so an odd count before CR LF is a malformed frame.
    const bool halfByte = highNibble_;
    resetFrame();
    if (halfByte || total < 3) {
        ++stats_.framingErrors;
        return;
    }
    uint16_t pduSize;
    uint8_t receivedLrc;
    if (trailingLrc) {
        pduSize = kMaxPdu;
        receivedLrc = trailingValue;
    } else {
        pduSize = static_cast<uint16_t>(total - 2);
        receivedLrc = frame_.pdu[pduSize];
    }
    if (pduSize < 1 || pduSize > kMaxPdu) {
        ++stats_.framingErrors;
        return;
    }
    uint8_t sum = frame_.unit;
    for (uint16_t i = 0; i < pduSize; ++i) sum = static_cast<uint8_t>(sum + frame_.pdu[i]);
    if (static_cast<uint8_t>(sum + receivedLrc) != 0) {
        ++stats_.crcErrors;  // LRC error
        return;
    }
    if (hasFrame_) {
        ++stats_.framingErrors;
        return;
    }
    frame_.size = pduSize;
    frame_.broadcast = (frame_.unit == 0);
    frame_.response = false;
    hasFrame_ = true;
    ++stats_.rxFrames;
}
Frame* AsciiPort::receive() {
    if (!hasFrame_) return nullptr;
    hasFrame_ = false;
    return &frame_;
}
void AsciiPort::task() {
    // Do not decode over a frame that receive() has not delivered yet.
    if (hasFrame_) return;
    while (stream_.available() > 0) {
        const int raw = stream_.read();
        if (raw < 0) break;
        const char c = static_cast<char>(raw);
        ++stats_.rxBytes;
        lastCharMs_ = static_cast<uint32_t>(millis());
        if (c == ':') {
            // Serial Line V1.02, 2.5.2.1: "Each reception of a ':' character
            // means a beginning of a new message"; a frame left half-way is
            // dropped and counted.
            if (inFrame_) ++stats_.framingErrors;
            resetFrame();
            inFrame_ = true;
            continue;
        }
        if (!inFrame_) continue;
        if (crPending_) {
            if (static_cast<uint8_t>(c) == endDelimiter_) {
                crPending_ = false;
                finishFrame();
                if (hasFrame_) {
                    // Keep the bytes after this delimiter for the next task();
                    // they may contain a second complete ASCII frame.
                    return;
                }
                continue;
            }
            // CR is only legal immediately before the end delimiter.
            crPending_ = false;
            inFrame_ = false;
            resetFrame();
            ++stats_.framingErrors;
            continue;
        }
        if (static_cast<uint8_t>(c) == endDelimiter_) {
            // A frame without the mandatory CR is malformed.
            inFrame_ = false;
            resetFrame();
            ++stats_.framingErrors;
            continue;
        }
        if (c == '\r') {
            crPending_ = true;
            continue;
        }
        const int8_t value = hexValue(c);
        if (value < 0) {
            inFrame_ = false;
            resetFrame();
            ++stats_.framingErrors;
            continue;
        }
        if (!highNibble_) {
            nibble_ = static_cast<uint8_t>(value);
            highNibble_ = true;
        } else {
            consumeByte(static_cast<uint8_t>((nibble_ << 4) | static_cast<uint8_t>(value)));
            highNibble_ = false;
        }
    }
    if (inFrame_ && static_cast<uint32_t>(millis() - lastCharMs_) > timeoutMs_) {
        inFrame_ = false;
        resetFrame();
        ++stats_.timeouts;
    }
}
bool AsciiPort::send(const Frame& frame) {
    if (frame.size < 1 || frame.size > kMaxPdu) return false;
    uint8_t sum = frame.unit;
    for (uint16_t i = 0; i < frame.size; ++i) sum = static_cast<uint8_t>(sum + frame.pdu[i]);
    const uint8_t check = static_cast<uint8_t>(-sum);
    driveDriverLines(true);
    if (dePin_ >= 0 || rePin_ >= 0) delayMicroseconds(50);
    bool ok = stream_.write(static_cast<uint8_t>(':')) == 1;
    if (ok) ok = writeHex(stream_, frame.unit);
    for (uint16_t i = 0; ok && i < frame.size; ++i) ok = writeHex(stream_, frame.pdu[i]);
    if (ok) ok = writeHex(stream_, check);
    if (ok) ok = stream_.write(static_cast<uint8_t>('\r')) == 1;
    if (ok) ok = stream_.write(endDelimiter_) == 1;
    stream_.flush();
    if (dePin_ >= 0 || rePin_ >= 0) {
        delayMicroseconds(50);
        driveDriverLines(false);
    }
    if (ok) {
        ++stats_.txFrames;
        // ':' + unit (2) + PDU (2 per byte) + LRC (2) + CR + end delimiter.
        stats_.txBytes += static_cast<uint32_t>(frame.size) * 2U + 7U;
    }
    return ok;
}
}
