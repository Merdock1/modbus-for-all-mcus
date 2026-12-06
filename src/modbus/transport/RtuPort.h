#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
class RtuPort : public Port {
  public:
    /** dePin = -1 means no driver-enable pin (auto-direction module). */
    RtuPort(Stream& stream, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
    /** Same, with a named polarity instead of a bool. */
    RtuPort(Stream& stream, int16_t dePin, DePolarity polarity, uint32_t baud = 9600);
#if defined(ARDUINO)
    RtuPort(HardwareSerial& stream, int16_t dePin = -1, bool deDirect = true,
            uint32_t baud = 9600);
    RtuPort(HardwareSerial& stream, int16_t dePin, DePolarity polarity,
            uint32_t baud = 9600);
#endif
    bool begin() override;
    void task() override;
    Frame* receive() override;
    bool send(const Frame& frame) override;
    bool usesTransactionIds() const override { return false; }
    bool isSerialLine() const override { return true; }
    bool configureSerial(uint32_t baud, uint32_t config) override;
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
    void discardInput() override;
    void setBaudrate(uint32_t baud);
    void setInterFrameTime(uint32_t microseconds) { interFrameUs_ = microseconds; }
  private:
    void parse();
    uint16_t crc16(uint8_t address, const uint8_t* data, uint16_t length) const;
    Stream& stream_;
    int16_t dePin_;
    bool deDirect_;
    uint32_t baud_;
    uint32_t interFrameUs_;
    uint32_t charUs_;
    uint32_t lastByteUs_ = 0;
#if defined(ARDUINO)
    HardwareSerial* hardware_ = nullptr;
#endif
    uint8_t tail_[2] = {0, 0};
    uint8_t tailLen_ = 0;
    uint16_t pduLen_ = 0;
    uint16_t rxLen_ = 0;
    Frame pending_;
    bool hasPending_ = false;
    bool gapSeen_ = false;
    PortStats stats_;
};
}
