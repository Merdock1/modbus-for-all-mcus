#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
class RtuPort : public Port {
  public:
    RtuPort(Stream& stream, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
    bool begin() override;
    void task() override;
    bool receive(Frame& frame) override;
    bool send(const Frame& frame) override;
    bool usesTransactionIds() const override { return false; }
    bool isSerialLine() const override { return true; }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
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
    uint32_t lastByteUs_ = 0;
    uint8_t rx_[kMaxRtuAdu];
    uint16_t rxLen_ = 0;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
}
