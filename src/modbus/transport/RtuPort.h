#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
// RtuPort changes size with MODBUS_RTU_BACKGROUND_TX: see MODBUS_ABI in Config.h.
inline namespace MODBUS_ABI {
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
    /**
     * Receiver-enable pin, for a MAX485-style module that brings DE and RE out on
     * separate pins instead of tying them.  Without it the caller has to bridge
     * the two pins with a wire, and a floating RE leaves the receiver in an
     * undefined state: the transceiver never delivers RO to the MCU (measured on a
     * Nano + MAX485, 2026-12-08).
     *
     * Active low is the MAX485 case: RE low enables the receiver.  With this set,
     * begin() and send() drive RE together with DE, so one GPIO pair behaves as
     * the single level a tied pair would see.
     */
    void setReceiverEnablePin(int16_t pin, bool activeHigh = false) {
        rePin_ = pin;
        reDirect_ = activeHigh;
    }
    int16_t receiverEnablePin() const { return rePin_; }
    void setBaudrate(uint32_t baud);
    void setInterFrameTime(uint32_t microseconds) { interFrameUs_ = microseconds; }
#if MODBUS_RTU_BACKGROUND_TX
    /** True while a frame handed over by send() is still leaving the UART. */
    bool transmitting() const { return txBusy_; }
#endif
  private:
    void parse();
    /** Drive DE and RE for transmit (true) or receive (false). */
    void driveDriverLines(bool transmit);
    uint16_t crc16(uint8_t address, const uint8_t* data, uint16_t length) const;
    Stream& stream_;
    int16_t dePin_;
    int16_t rePin_ = -1;
    bool reDirect_ = false;   // MAX485: RE active low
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
#if MODBUS_RTU_BACKGROUND_TX
    /** Releases the driver once the frame handed to the UART has left. */
    void serviceTx();
    /** Waits for the frame handed to the UART, then releases the driver. */
    void finishTx();
    bool txIdle() const;
    uint32_t txEndUs_ = 0;     // earliest end: start + characters x 11 bits + 1 character
    uint32_t txIdleUs_ = 0;    // when the UART buffer was first seen empty
    uint16_t txBytes_ = 0;     // bytes of the frame in flight, for the statistics
    uint8_t txRoom_ = 0;       // free transmit space of the idle UART, read in begin()
    bool txBusy_ = false;
    bool txIdleSeen_ = false;
#endif
};
}  // inline namespace MODBUS_ABI
}
