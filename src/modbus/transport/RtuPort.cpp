#include "RtuPort.h"
namespace modbus {
RtuPort::RtuPort(Stream& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), dePin_(dePin), deDirect_(deDirect), baud_(baud), interFrameUs_(1750) {
    setBaudrate(baud);
}
RtuPort::RtuPort(Stream& stream, int16_t dePin, DePolarity polarity, uint32_t baud)
    : RtuPort(stream, dePin, polarity == DePolarity::ActiveHigh, baud) {}
#if defined(ARDUINO)
RtuPort::RtuPort(HardwareSerial& stream, int16_t dePin, bool deDirect, uint32_t baud)
    : stream_(stream), dePin_(dePin), deDirect_(deDirect), baud_(baud), interFrameUs_(1750),
      hardware_(&stream) {
    setBaudrate(baud);
}
RtuPort::RtuPort(HardwareSerial& stream, int16_t dePin, DePolarity polarity, uint32_t baud)
    : RtuPort(stream, dePin, polarity == DePolarity::ActiveHigh, baud) {}
#endif
void RtuPort::setBaudrate(uint32_t baud) {
    baud_ = baud ? baud : 9600;
    interFrameUs_ = (baud_ > 19200) ? 1750UL : (38500000UL / baud_);
    charUs_ = 11000000UL / baud_;  // 11 bits per character
}
bool RtuPort::configureSerial(uint32_t baud, uint32_t config) {
#if defined(ARDUINO)
    if (!hardware_) return false;
#if defined(ESP8266)
    // SerialConfig is a 8-bit enum class on this core.
    hardware_->begin(baud, static_cast<SerialConfig>(static_cast<uint8_t>(config)));
#else
    hardware_->begin(baud, config);
#endif
    setBaudrate(baud);
    return true;
#else
    (void)baud;
    (void)config;
    return false;
#endif
}
void RtuPort::driveDriverLines(bool transmit) {
    if (dePin_ >= 0) {
        // Active high (MAX485) drives DE high to transmit; ActiveLow inverts.
        digitalWrite(static_cast<uint8_t>(dePin_), (transmit == deDirect_) ? HIGH : LOW);
    }
    if (rePin_ >= 0) {
        // MAX485 RE is active low: low enables reception, high disables it, so it
        // ends up on the same level as DE and a bridged pair behaves identically.
        digitalWrite(static_cast<uint8_t>(rePin_), (transmit == reDirect_) ? LOW : HIGH);
    }
}
bool RtuPort::begin() {
    if (dePin_ >= 0) pinMode(static_cast<uint8_t>(dePin_), OUTPUT);
    if (rePin_ >= 0) pinMode(static_cast<uint8_t>(rePin_), OUTPUT);
    driveDriverLines(false);   // receive
    // Neither UART pin is reconfigured here, on purpose.  pinMode() on a pin the
    // UART is using detaches the peripheral: on ESP32 it leaves the pin matrix
    // (the line went silent, 0 of 198 requests answered) and on STM32 it leaves
    // the alternate function (the slave received nothing, req=0).  Removing the
    // call took the same link from 81 % to 1000 of 1000.  A sketch that needs a
    // pull-up on a wired TTL line sets it itself, on the platforms where the pin
    // is a plain GPIO.
    rxLen_ = 0;
    pduLen_ = 0;
    tailLen_ = 0;
    hasPending_ = false;
    // A gap noted before begin() belongs to the previous session: without this
    // the first frame after a restart could count one extra framing error.
    gapSeen_ = false;
    lastByteUs_ = static_cast<uint32_t>(micros());
#if MODBUS_RTU_BACKGROUND_TX
    txBusy_ = false;
    {
        const int room = stream_.availableForWrite();
        txRoom_ = room <= 0 ? 0 : (room > 255 ? 255 : static_cast<uint8_t>(room));
    }
#endif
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
Frame* RtuPort::receive() {
    if (!hasPending_) return nullptr;
    hasPending_ = false;
    return &pending_;
}
void RtuPort::parse() {
    if (rxLen_ < 4 || rxLen_ > kMaxRtuAdu || pduLen_ < 1 || tailLen_ != 2) {
        ++stats_.framingErrors;
        return;
    }
    const uint16_t received = static_cast<uint16_t>(tail_[0]) |
                              static_cast<uint16_t>(static_cast<uint16_t>(tail_[1]) << 8);
    const uint16_t computed = crc16(pending_.unit, pending_.pdu, pduLen_);
    if (received != computed) {
        ++stats_.crcErrors;
        return;
    }
    if (pduLen_ > kMaxPdu) {
        ++stats_.framingErrors;
        return;
    }
    if (hasPending_) {
        ++stats_.overrunErrors;
        return;
    }
    pending_.size = pduLen_;
    pending_.broadcast = (pending_.unit == 0);
    pending_.response = false;
    hasPending_ = true;
    ++stats_.rxFrames;
}
void RtuPort::task() {
#if MODBUS_RTU_BACKGROUND_TX
    // A frame still leaving owns the line: nothing is read until it is out.
    if (txBusy_) {
        serviceTx();
        if (txBusy_) return;
    }
#endif
    // The service owns the last delivered frame until it calls receive().
    // Never read into pending_ while a validated frame is still pending.
    if (hasPending_) return;
    if (stream_.available() <= 0) {
        // Silence is only proven here: the receive buffer is empty *now*.
        // The time between two reads is the sketch's loop period, not a gap
        // on the line, so it must never be used to split or discard a frame.
        if (rxLen_ == 0) return;
        const uint32_t gap = static_cast<uint32_t>(micros()) - lastByteUs_;
        if (gap >= interFrameUs_) {
            parse();
            rxLen_ = 0;
            pduLen_ = 0;
            tailLen_ = 0;
            gapSeen_ = false;
        } else if (gap > ((baud_ > 19200) ? 750UL : (charUs_ + (charUs_ >> 1)))) {
            // t1.5.  MODBUS over Serial Line V1.02, 2.5.1.1: a silence longer
            // than 1.5 character times inside a frame breaks it.  The same
            // section: above 19200 Bps "it is recommended to use a value of
            // 750 us for the inter-character time-out (t1.5)", so that is the
            // figure there, not 1.5 characters (143 us at 115200).
            gapSeen_ = true;   // the frame is broken if more bytes follow
        }
        return;
    }
    while (stream_.available() > 0) {
        const uint32_t now = static_cast<uint32_t>(micros());
        if (gapSeen_) {
            gapSeen_ = false;
            rxLen_ = 0;
            pduLen_ = 0;
            tailLen_ = 0;
            ++stats_.framingErrors;
        }
        if (rxLen_ >= 4 && (now - lastByteUs_) >= interFrameUs_ && tailLen_ == 2 &&
            crc16(pending_.unit, pending_.pdu, pduLen_) ==
                (static_cast<uint16_t>(tail_[0]) |
                 static_cast<uint16_t>(static_cast<uint16_t>(tail_[1]) << 8))) {
            // The sketch did not poll for longer than t3.5 and what was read
            // before is already a complete, valid frame: these bytes start a new one.
            parse();
            rxLen_ = 0;
            pduLen_ = 0;
            tailLen_ = 0;
            if (hasPending_) return;  // keep the next bytes for the next task()
        }
        const int value = stream_.read();
        if (value < 0) break;
        if (rxLen_ >= kMaxRtuAdu) {
            rxLen_ = 0;
            pduLen_ = 0;
            tailLen_ = 0;
            ++stats_.framingErrors;
            ++stats_.overrunErrors;
            while (stream_.available() > 0) stream_.read();
            return;
        }
        const uint8_t byte = static_cast<uint8_t>(value);
        if (rxLen_ == 0) {
            pending_.unit = byte;
            pduLen_ = 0;
            tailLen_ = 0;
        } else if (tailLen_ < 2) {
            tail_[tailLen_++] = byte;
        } else {
            if (pduLen_ >= kMaxPdu) {
                rxLen_ = 0;
                pduLen_ = 0;
                tailLen_ = 0;
                ++stats_.framingErrors;
                ++stats_.overrunErrors;
                while (stream_.available() > 0) stream_.read();
                return;
            }
            pending_.pdu[pduLen_++] = tail_[0];
            tail_[0] = tail_[1];
            tail_[1] = byte;
        }
        ++rxLen_;
        ++stats_.rxBytes;
        lastByteUs_ = now;
    }
    if (rxLen_ > 0 && (static_cast<uint32_t>(micros()) - lastByteUs_) >= interFrameUs_) {
        parse();
        rxLen_ = 0;
        pduLen_ = 0;
        tailLen_ = 0;
    }
}
#if MODBUS_RTU_BACKGROUND_TX
bool RtuPort::txIdle() const {
    return const_cast<Stream&>(stream_).availableForWrite() >= static_cast<int>(txRoom_);
}
void RtuPort::serviceTx() {
    // The driver stays on until the last stop bit has left (SL 2.5.1.1, 2.4.1).
    // Two conditions, so neither a baud-rate error nor a buffer that hides the
    // hardware FIFO can release it early: the time of the frame has passed, and
    // the UART buffer has been seen empty for two characters (what can still sit
    // in the transmit register and the shift register).
    const uint32_t now = static_cast<uint32_t>(micros());
    if (!txIdle()) {
        txIdleSeen_ = false;
        return;
    }
    if (!txIdleSeen_) {
        txIdleSeen_ = true;
        txIdleUs_ = now;
    }
    if (static_cast<int32_t>(now - txEndUs_) < 0) return;
    if ((now - txIdleUs_) < 2U * charUs_) return;
    if (dePin_ >= 0 || rePin_ >= 0) driveDriverLines(false);
    lastByteUs_ = now;   // the next frame waits t3.5 from here
    ++stats_.txFrames;
    stats_.txBytes += txBytes_;
    txBusy_ = false;
}
void RtuPort::finishTx() {
    stream_.flush();
    const uint32_t now = static_cast<uint32_t>(micros());
    if (static_cast<int32_t>(txEndUs_ - now) > 0) delayMicroseconds(txEndUs_ - now);
    if (dePin_ >= 0 || rePin_ >= 0) {
        delayMicroseconds(50);
        driveDriverLines(false);
    }
    lastByteUs_ = static_cast<uint32_t>(micros());
    ++stats_.txFrames;
    stats_.txBytes += txBytes_;
    txBusy_ = false;
}
#endif
bool RtuPort::send(const Frame& frame) {
    if (frame.size < 1 || frame.size > kMaxPdu) return false;
#if MODBUS_RTU_BACKGROUND_TX
    // One frame at a time on the line: finish the previous one first.
    if (txBusy_) finishTx();
#endif
    // SL §2.5.1.1: keep the line silent for t3.5 before driving the driver
    // enable.  Without this a fast reply can collide with the last request
    // byte (M3).
    if (lastByteUs_ != 0) {
        const uint32_t elapsed = static_cast<uint32_t>(micros()) - lastByteUs_;
        if (elapsed < interFrameUs_) delayMicroseconds(interFrameUs_ - elapsed);
    }
    const uint8_t address = frame.unit;
    const uint16_t crc = crc16(address, frame.pdu, frame.size);
#if MODBUS_RTU_BACKGROUND_TX
    {
        const int room = stream_.availableForWrite();
        if (room > static_cast<int>(txRoom_)) {
            txRoom_ = room > 255 ? 255 : static_cast<uint8_t>(room);
        }
        // Background only when the whole ADU fits in the idle UART buffer: then it
        // leaves as one continuous stream (SL 2.5.1.1, no gap > t1.5) without help.
        // A broadcast (unit 0) takes the blocking path: the master's turnaround
        // delay (SL 2.4.1) is counted from the real end of its transmission.
        if (address != 0 && txRoom_ > 0 && room >= static_cast<int>(frame.size) + 3) {
            driveDriverLines(true);
            if (dePin_ >= 0 || rePin_ >= 0) delayMicroseconds(50);
            const uint32_t start = static_cast<uint32_t>(micros());
            bool sent = stream_.write(address) == 1;
            if (sent) sent = stream_.write(frame.pdu, frame.size) == frame.size;
            if (sent) sent = stream_.write(static_cast<uint8_t>(crc & 0xFF)) == 1;
            if (sent) sent = stream_.write(static_cast<uint8_t>(crc >> 8)) == 1;
            // 11 bits per character (SL 2.5.1: 8E1, 8O1 or 8N2), plus one of margin.
            txEndUs_ = start + (static_cast<uint32_t>(frame.size) + 4U) * charUs_;
            txBytes_ = static_cast<uint16_t>(frame.size + 3U);
            txIdleSeen_ = false;
            txBusy_ = true;
            if (!sent) {
                // Release at once, as the blocking path does on a failed write.
                stream_.flush();
                if (dePin_ >= 0 || rePin_ >= 0) {
                    delayMicroseconds(50);
                    driveDriverLines(false);
                }
                lastByteUs_ = static_cast<uint32_t>(micros());
                txBusy_ = false;
            }
            return sent;
        }
    }
#endif
    driveDriverLines(true);
    if (dePin_ >= 0 || rePin_ >= 0) delayMicroseconds(50);
    bool ok = stream_.write(address) == 1;
    if (ok) ok = stream_.write(frame.pdu, frame.size) == frame.size;
    if (ok) ok = stream_.write(static_cast<uint8_t>(crc & 0xFF)) == 1;
    if (ok) ok = stream_.write(static_cast<uint8_t>(crc >> 8)) == 1;
    stream_.flush();
    // TX also occupies the line: the next send must wait t3.5 from here.
    lastByteUs_ = static_cast<uint32_t>(micros());
    if (dePin_ >= 0 || rePin_ >= 0) {
        delayMicroseconds(50);
        driveDriverLines(false);
    }
    if (ok) {
        ++stats_.txFrames;
        stats_.txBytes += static_cast<uint32_t>(frame.size) + 3U;
    }
    return ok;
}
void RtuPort::discardInput() {
    while (stream_.available() > 0) stream_.read();
    rxLen_ = 0;
    pduLen_ = 0;
    tailLen_ = 0;
    hasPending_ = false;
    lastByteUs_ = static_cast<uint32_t>(micros());
}
}
