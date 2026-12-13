#pragma once
/**
 * Easy layer: the whole serial-line setup in one object.
 *
 *   #include <ModbusEasy.h>
 *
 *   enum { ANALOG_IN, SETPOINT, TOTAL };
 *   uint16_t reg[TOTAL];
 *   ModbusRtuSlave slave(Serial, 1);
 *
 *   void setup() { slave.holding(0, reg, TOTAL); slave.begin(9600); }
 *   void loop()  { slave.task(); reg[ANALOG_IN] = analogRead(A0); }
 *
 * Nothing here adds protocol logic: everything runs through RegisterBank,
 * RtuPort, Server, Client and PollTable.  Include <modbus/Modbus.h> (or this
 * header) and use the classes above when you need the full API.
 */
#include "modbus/Modbus.h"
#include "modbus/RtuPort.h"

#if !defined(ARDUINO)
  #error "ModbusEasy.h needs the Arduino core; include <modbus/Modbus.h> on other platforms"
#endif

/**
 * RTU slave in one object: owns the register bank, the port and the server.
 * The value arrays belong to the sketch and must outlive this object.
 */
class ModbusRtuSlave {
  public:
    /**
     * @param serial UART of the bus.
     * @param id     slave address 1..247.
     * @param dePin  -1 for an auto-direction RS-485 module, or the DE/RE GPIO.
     */
    ModbusRtuSlave(HardwareSerial& serial, uint8_t id, int16_t dePin = -1)
        : bank_(blocks_, MODBUS_EASY_BLOCKS),
          port_(serial, dePin, modbus::DePolarity::ActiveHigh, 9600), server_(port_, bank_, id),
          uart_(&serial) {}
    /** Same, for a Stream the sketch already configured (SoftwareSerial, Serial1 on STM32). */
    ModbusRtuSlave(Stream& stream, uint8_t id, uint32_t baud, int16_t dePin = -1)
        : bank_(blocks_, MODBUS_EASY_BLOCKS),
          port_(stream, dePin, modbus::DePolarity::ActiveHigh, baud), server_(port_, bank_, id) {}

    /** Map holding registers (FC03/06/10/17).  `first` is the Modbus address. */
    bool holding(uint16_t first, uint16_t* values, uint16_t count) {
        return bank_.addHolding(first, values, count);
    }
    /** Map coils (FC01/05/0F).  Values are 0 or 1. */
    bool coils(uint16_t first, uint16_t* values, uint16_t count) {
        return bank_.addCoils(first, values, count);
    }
    /** Map input registers (FC04).  The master can only read them. */
    bool inputs(uint16_t first, uint16_t* values, uint16_t count) {
        return bank_.addInputs(first, values, count);
    }
    /** Map discrete inputs (FC02).  The master can only read them. */
    bool discretes(uint16_t first, uint16_t* values, uint16_t count) {
        return bank_.addDiscretes(first, values, count);
    }
    /** Configure the UART (8E1 by default) and start answering. */
    bool begin(uint32_t baud = 9600, uint32_t config = SERIAL_8E1);
#if defined(ESP32)
    /** ESP32 only: configure the UART on these pins and start. */
    bool begin(uint32_t baud, uint32_t config, int8_t rxPin, int8_t txPin);
#endif
    /** Serve the bus.  Call it from loop(); never put delay() around it. */
    void task() { server_.task(); }
    /** CRC and framing errors seen on the bus, for diagnostics. */
    uint16_t errorCount() const;
#if MODBUS_ENABLE_ON_WRITE
    /** Notified once per accepted master write (see Server::onWrite). */
    void onWrite(modbus::Server::WriteCallback callback, void* context = nullptr) {
        server_.onWrite(callback, context);
    }
#endif
    /** Full API when the sketch needs it. */
    modbus::Server& server() { return server_; }
    modbus::RegisterBank& bank() { return bank_; }
  private:
    modbus::RegisterBank::Block blocks_[(MODBUS_EASY_BLOCKS)];
    modbus::RegisterBank bank_;
    modbus::RtuPort port_;
    modbus::Server server_;
    HardwareSerial* uart_ = nullptr;
};

/**
 * RTU master in one object: a request table plus the client behind it.
 *
 *   uint16_t sensors[9];
 *   ModbusRtuMaster master(Serial1);
 *   void setup() { master.readHolding(2, 0, 9, sensors, 200); master.begin(9600); }
 *   void loop()  { master.task(); }
 */
class ModbusRtuMaster {
  public:
    ModbusRtuMaster(HardwareSerial& serial, int16_t dePin = -1, uint32_t timeoutMs = 1000)
        : port_(serial, dePin, modbus::DePolarity::ActiveHigh, 9600),
          client_(port_, millis, timeoutMs), table_(client_, millis), uart_(&serial) {}
    ModbusRtuMaster(Stream& stream, uint32_t baud, int16_t dePin = -1, uint32_t timeoutMs = 1000)
        : port_(stream, dePin, modbus::DePolarity::ActiveHigh, baud),
          client_(port_, millis, timeoutMs), table_(client_, millis) {}
    /** Configure the UART (8E1 by default) and start the table. */
    bool begin(uint32_t baud = 9600, uint32_t config = SERIAL_8E1);
#if defined(ESP32)
    /** ESP32 only: configure the UART on these pins and start. */
    bool begin(uint32_t baud, uint32_t config, int8_t rxPin, int8_t txPin);
#endif
    /** Read holding registers every `everyMs` (0 = only on request).  -1 if full. */
    int8_t readHolding(uint8_t id, uint16_t address, uint16_t count, uint16_t* values,
                       uint16_t everyMs) {
        return table_.readHolding(id, address, count, values, everyMs);
    }
    int8_t readInputs(uint8_t id, uint16_t address, uint16_t count, uint16_t* values,
                      uint16_t everyMs) {
        return table_.readInputs(id, address, count, values, everyMs);
    }
    int8_t readCoils(uint8_t id, uint16_t address, uint16_t count, bool* values,
                     uint16_t everyMs) {
        return table_.readCoils(id, address, count, values, everyMs);
    }
    int8_t readDiscretes(uint8_t id, uint16_t address, uint16_t count, bool* values,
                         uint16_t everyMs) {
        return table_.readDiscretes(id, address, count, values, everyMs);
    }
    int8_t writeHolding(uint8_t id, uint16_t address, uint16_t count,
                        const uint16_t* values, uint16_t everyMs) {
        return table_.writeHolding(id, address, count, values, everyMs);
    }
    int8_t writeCoils(uint8_t id, uint16_t address, uint16_t count, const bool* values,
                      uint16_t everyMs) {
        return table_.writeCoils(id, address, count, values, everyMs);
    }
    /**
     * Run this line as soon as the bus is free: the only turn of an on-demand
     * line, one extra turn of a periodic one.  See PollTable::request().
     */
    bool request(int8_t line) { return table_.request(line); }
    /** True until the answer (or the time-out) of the last request arrives. */
    bool pending(int8_t line) const { return table_.pending(line); }
    /**
     * Completes the pending exchange and starts the next one.  It never waits
     * for a reply; on a serial line it returns after the frame has been sent
     * (see the timing note in docs/API.md).
     */
    void task() { table_.task(); }
    /** Last exchange of this line succeeded. */
    bool ok(int8_t line) const { return table_.ok(line); }
    /** Consecutive failures of this line. */
    uint8_t fails(int8_t line) const { return table_.fails(line); }
    modbus::Result lastResult(int8_t line) const { return table_.lastResult(line); }
    /** Full API when the sketch needs it. */
    modbus::Client& client() { return client_; }
  private:
    modbus::RtuPort port_;
    modbus::Client client_;
    modbus::PollTable table_;
    HardwareSerial* uart_ = nullptr;
};

// Definitions that need the port and UART types.
inline bool ModbusRtuSlave::begin(uint32_t baud, uint32_t config) {
    // Stream variant: the sketch opened the port, so only begin() is left.  The
    // baud rate is recorded so the transport times frames at the real speed.
    if (!uart_) {
        port_.setBaudrate(baud);
        (void)config;  // 8E1 is whatever the sketch configured
        return server_.begin();
    }
#if defined(ESP8266)
    // SerialConfig is an 8-bit enum class on this core; RtuPort::configureSerial()
    // already does this conversion for the same reason.
    uart_->begin(baud, static_cast<SerialConfig>(static_cast<uint8_t>(config)));
#else
    uart_->begin(baud, config);
#endif
    port_.setBaudrate(baud);
    return server_.begin();
}
inline uint16_t ModbusRtuSlave::errorCount() const {
    const modbus::PortStats& stats = port_.stats();
    return static_cast<uint16_t>(stats.crcErrors + stats.framingErrors);
}
inline bool ModbusRtuMaster::begin(uint32_t baud, uint32_t config) {
    if (!uart_) {
        port_.setBaudrate(baud);
        (void)config;
        return client_.begin();
    }
#if defined(ESP8266)
    // SerialConfig is an 8-bit enum class on this core; RtuPort::configureSerial()
    // already does this conversion for the same reason.
    uart_->begin(baud, static_cast<SerialConfig>(static_cast<uint8_t>(config)));
#else
    uart_->begin(baud, config);
#endif
    port_.setBaudrate(baud);
    return client_.begin();
}
#if defined(ESP32)
inline bool ModbusRtuSlave::begin(uint32_t baud, uint32_t config, int8_t rxPin, int8_t txPin) {
    if (!uart_) {  // Stream variant: the sketch owns the port and its pins
        port_.setBaudrate(baud);
        (void)config;
        (void)rxPin;
        (void)txPin;
        return server_.begin();
    }
    uart_->begin(baud, config, rxPin, txPin);
    port_.setBaudrate(baud);
    return server_.begin();
}
inline bool ModbusRtuMaster::begin(uint32_t baud, uint32_t config, int8_t rxPin, int8_t txPin) {
    if (!uart_) {
        port_.setBaudrate(baud);
        (void)config;
        (void)rxPin;
        (void)txPin;
        return client_.begin();
    }
    uart_->begin(baud, config, rxPin, txPin);
    port_.setBaudrate(baud);
    return client_.begin();
}
#endif
