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
    /**
     * Receiver-enable pin, for a MAX485-style module that brings DE and RE out on
     * separate pins.  Active low is the MAX485 case.  With this set, begin() and
     * send() drive RE together with DE, exactly as RtuPort does -- without it a
     * floating /RE leaves the receiver off and the port hears nothing.
     */
    void setReceiverEnablePin(int16_t pin, bool activeHigh = false) {
        rePin_ = pin;
        reDirect_ = activeHigh;
    }
    int16_t receiverEnablePin() const { return rePin_; }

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
    /** Drive DE and RE for transmit (true) or receive (false). */
    void driveDriverLines(bool transmit);
    Stream& stream_;
#if defined(ARDUINO)
    HardwareSerial* hardware_ = nullptr;
#endif
    int16_t dePin_;
    bool deDirect_;
    // The other half of a MAX485 pair, when the module brings DE and /RE out on two
    // pins instead of tying them.  Same meaning and same levels as in RtuPort.
    int16_t rePin_ = -1;
    bool reDirect_ = false;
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
