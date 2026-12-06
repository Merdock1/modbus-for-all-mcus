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
    /**
     * Pin of the receive line, so begin() can hold it at the idle level with a
     * pull-up.  Pass the number the sketch gives the UART (Serial1.begin(9600,
     * SERIAL_8E1, 16, 17) -> 16).  -1 disables it, which is right for an
     * auto-direction transceiver because its RO pin always drives.
     *
     * A UART line rests HIGH.  Wired TTL board to board has no transceiver
     * holding that level, so a floating RX picks up noise, the receiver sees a
     * stray start bit and loses the frame header.  Measured on an ESP32-S3
     * talking TTL to an STM32F411: the slave answered 1458 of 1458 requests
     * while the master reported 19 % of the frames corrupt, and a pull-up took
     * the link from 81 % to 97 %.
     */
    void setRxPin(int16_t pin) { rxPin_ = pin; }
    int16_t rxPin() const { return rxPin_; }
    /**
     * Pin of the transmit line.  With a wired TTL line the TX must be left at the
     * idle level HIGH after begin(), never floating: an open TX pulls the other
     * board's RX to noise exactly like a floating RX does.  Pass the number the
     * sketch gives the UART (Serial1.begin(9600, SERIAL_8E1, 16, 17) -> 17).
     * -1 leaves the pin to the UART driver, which is what a transceiver needs.
     */
    void setTxPin(int16_t pin) { txPin_ = pin; }
    int16_t txPin() const { return txPin_; }
  private:
    void parse();
    uint16_t crc16(uint8_t address, const uint8_t* data, uint16_t length) const;
    Stream& stream_;
    int16_t dePin_;
    int16_t rxPin_ = -1;   // -1: the sketch owns the pin (transceiver drives it)
    int16_t txPin_ = -1;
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
