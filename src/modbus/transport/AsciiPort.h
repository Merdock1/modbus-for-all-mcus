#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
/**
 * MODBUS ASCII transport (SL §2.5.2): ':' + hex ADU + LRC + CR LF.
 * The port is serial-line only and has no transaction ids.
 */
class AsciiPort : public Port {
  public:
    AsciiPort(Stream& stream, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
    bool begin() override;
    void task() override;
    bool receive(Frame& frame) override;
    bool send(const Frame& frame) override;
    bool usesTransactionIds() const override { return false; }
    bool isSerialLine() const override { return true; }
    bool isAsciiLine() const override { return true; }
    void setAsciiDelimiter(uint8_t delimiter) override { delimiter_ = delimiter; }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
    void setInterCharacterTimeout(uint32_t milliseconds) { timeoutMs_ = milliseconds; }
  private:
    void parse();
    static uint8_t lrc(const uint8_t* data, uint16_t length);
    static int8_t hexValue(char c);
    static void writeHex(Stream& stream, uint8_t value);
    Stream& stream_;
    int16_t dePin_;
    bool deDirect_;
    uint32_t timeoutMs_;
    uint32_t lastCharMs_;
    uint8_t delimiter_ = ':';
    char rx_[512];
    uint16_t rxLength_ = 0;
    uint8_t decoded_[256];
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
}
