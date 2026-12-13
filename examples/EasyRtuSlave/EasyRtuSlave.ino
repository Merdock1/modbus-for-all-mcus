/*
 * EasyRtuSlave - the simplest useful RTU slave.
 *
 * Pair: examples/EasyRtuMaster/.  The two run against each other as they come: same unit,
 * same speed and format, and the master only asks for addresses this slave has.
 *
 * THE MAP (unit 1)
 *   HR0    analog input A0                 this slave writes it
 *   HR1    seconds since boot              this slave writes it
 *   HR2    setpoint                        a master (or a SCADA) writes it
 *   COIL0  the on-board LED                EasyRtuMaster writes it
 *   Names come from an enum, so the loop reads like the application.
 *
 * Wiring (RS-485): TX -> DI, RX -> RO, A/B -> bus, GND.
 *   DE_PIN = -1 for a module with automatic direction; a GPIO for MAX485 (DE and /RE joined).
 *
 * USER SETTINGS: SLAVE_ID, BAUD, DE_PIN and, on an ESP32, the two pins.
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS: edit the following values
#if defined(ESP32)
  #define SERIAL_PORT Serial1
  #ifndef MB_RX
    #define MB_RX 18       // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17       // GPIO17 = U1TXD
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define SERIAL_PORT Serial1   // PA10/PA9 on a Black Pill
#else
  #define SERIAL_PORT Serial
#endif
#ifndef SLAVE_ID
  #define SLAVE_ID 1       // 1 to 247, one per slave on the bus (EasyRtuMaster asks unit 1)
#endif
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
    // 2) Configure the UART in the Modbus RTU format (8E1, the default of the serial line
    //    specification, 2.5.1) and start answering.
#if defined(ESP32)
    const bool started = slave.begin(BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    const bool started = slave.begin(BAUD, SERIAL_8E1);
#endif
    if (!started) {
        // Nothing is served until begin() succeeds: make it visible.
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
