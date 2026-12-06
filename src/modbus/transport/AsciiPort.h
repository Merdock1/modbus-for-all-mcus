#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
/**
 * MODBUS ASCII transport (SL §2.5.2): ':' + hex ADU + LRC + CR + end delimiter.
 * The start character is always ':'; the end delimiter defaults to LF and may
 * be changed by FC08/03.  Decoding is streamed directly into one Frame, so no
 * 512+256 byte scratch buffers are needed on ATmega328P.
 */
class AsciiPort : public Port {
  public:
    /** dePin = -1 means no driver-enable pin (auto-direction module). */
    AsciiPort(Stream& stream, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
    /** Same, with a named polarity instead of a bool. */
    AsciiPort(Stream& stream, int16_t dePin, DePolarity polarity, uint32_t baud = 9600);
#if defined(ARDUINO)
    AsciiPort(HardwareSerial& stream, int16_t dePin = -1, bool deDirect = true,
              uint32_t baud = 9600);
    AsciiPort(HardwareSerial& stream, int16_t dePin, DePolarity polarity,
              uint32_t baud = 9600);
#endif
    bool begin() override;
    void task() override;
    Frame* receive() override;
    bool send(const Frame& frame) override;
    bool usesTransactionIds() const override { return false; }
    bool isSerialLine() const override { return true; }
    bool isAsciiLine() const override { return true; }
    bool configureSerial(uint32_t baud, uint32_t config) override;
    void discardInput() override;
    void setAsciiDelimiter(uint8_t delimiter) override { endDelimiter_ = delimiter; }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
    void setInterCharacterTimeout(uint32_t milliseconds) { timeoutMs_ = milliseconds; }
  private:
    void resetFrame();
    void consumeByte(uint8_t value);
    void finishFrame();
    static uint8_t lrc(const uint8_t* data, uint16_t length);
    static int8_t hexValue(char c);
    static void writeHex(Stream& stream, uint8_t value);
    Stream& stream_;
#if defined(ARDUINO)
    HardwareSerial* hardware_ = nullptr;
#endif
    int16_t dePin_;
    int16_t rxPin_ = -1;
    int16_t txPin_ = -1;
    bool deDirect_;
    uint32_t timeoutMs_;
    uint32_t lastCharMs_;
    uint8_t endDelimiter_ = '\n';
    Frame frame_;
    bool hasFrame_ = false;
    bool inFrame_ = false;
    bool crPending_ = false;
    bool highNibble_ = false;
    uint8_t nibble_ = 0;
    uint16_t decodedCount_ = 0;
    uint8_t trailingLrc_ = 0;
    bool lrcInTrailing_ = false;
    PortStats stats_;
};
}
