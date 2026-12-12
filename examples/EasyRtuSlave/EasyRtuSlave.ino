/*
 * EasyRtuSlave - the simplest useful RTU slave.
 *
 * What it does:
 *   Publishes three holding registers and one coil to an RTU master:
 *     HR0 = analog input A0,  HR1 = seconds since boot,  HR2 = setpoint
 *     COIL0 = LED commanded by the master
 *   Names come from an enum, so the loop reads like the application.
 *
 * Wiring (RS-485): TX -> DI, RX -> RO, A/B -> bus, GND.
 *   DE_PIN = -1 for a module with automatic direction; a GPIO for MAX485.
 *
 * USER SETTINGS: SERIAL_PORT, SLAVE_ID, BAUD, DE_PIN.
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS: edit the following values
#if defined(ESP32)
  #define SERIAL_PORT Serial1
  #define RX_PIN 16
  #define TX_PIN 17
#else
  #define SERIAL_PORT Serial
#endif
#define SLAVE_ID 1
#define BAUD 9600
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define DE_PIN -1

// One name per register; the first name of each area is address 0.
enum : uint16_t { ANALOG_IN, SECONDS, SETPOINT, HR_COUNT };
enum : uint16_t { LED, COIL_COUNT };

uint16_t reg[HR_COUNT] = {0, 0, 0};
uint16_t coils[COIL_COUNT] = {0};

ModbusRtuSlave slave(SERIAL_PORT, SLAVE_ID, DE_PIN);

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Publish the sketch arrays; their addresses start at 0.
    slave.holding(0, reg, HR_COUNT);
    slave.coils(0, coils, COIL_COUNT);
    // 2) Configure the UART in the Modbus RTU format and start answering.
#if defined(ESP32)
    SERIAL_PORT.begin(BAUD, SERIAL_8E1, RX_PIN, TX_PIN);
    const bool started = slave.begin();
#else
    const bool started = slave.begin(BAUD, SERIAL_8E1);
#endif
    if (!started) {
        // Nothing is served until begin() succeeds: make it visible.
        pinMode(LED_BUILTIN, OUTPUT);
        for (;;) { digitalWrite(LED_BUILTIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Serve the bus on every pass; never add delay() here.
    slave.task();

    // Sketch -> master: publish inputs.
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        reg[ANALOG_IN] = static_cast<uint16_t>(analogRead(A0));
        reg[SECONDS]++;
    }
    // Master -> sketch: the master writes COIL0 and the LED follows.
    digitalWrite(LED_BUILTIN, coils[LED] ? HIGH : LOW);
}
