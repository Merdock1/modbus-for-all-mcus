/*
 * RtuServer - minimal Modbus RTU server for learning.
 *
 * What it does:
 *   Publishes two holding registers (HR0 = analog input A0, HR1 = seconds)
 *   and one coil (COIL0 = LED) to an RTU master.
 *   The registers are named with an enum, so the loop reads like the app.
 *
 * Wiring (RS-485):
 *   MCU TX -> DI, RX -> RO, A/B -> bus, GND.
 *   MB_DE_PIN = -1 for an auto-direction module (only TX/RX/VCC/GND);
 *   MB_DE_PIN = n for MAX485 with DE and /RE tied to GPIO n.
 *   All bus devices share GND and 120 ohm termination.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT and MB_DE_PIN below.
 *
 * Nano/Uno:
 *   32 holding registers by default; FC14/15 are compiled out on ATmega328P.
 *   Measured RTU server: about 676 B static, leaving room for the sketch.
 */
#include <ModbusForAllMCUs.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) GPIO16/17 are taken: choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif

// USER SETTINGS: edit the following values
#define MB_BAUD 9600
#ifndef MB_UNIT
  #define MB_UNIT 1   // overridable from the build (-DMB_UNIT=7), so one bus can hold several
#endif
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

// One name per register.  The first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SECONDS, HR_COUNT };
enum : uint16_t { COIL_LED, COIL_COUNT };

// The registers are plain arrays that belong to the sketch.
uint16_t holdingValues[HR_COUNT];
uint16_t coilValues[COIL_COUNT];

// Named variables: each one IS the register (same memory, no copy).
// Declare them after the arrays.
uint16_t& analogIn = holdingValues[HR_ANALOG_IN];
uint16_t& seconds   = holdingValues[HR_SECONDS];
modbus::Coil led(coilValues[COIL_LED]);     // behaves like a bool

modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Configure the UART in the Modbus RTU format and start answering.
    //    In ESP32 the pins are needed, so the UART is opened here.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    const bool started = server.begin();
#else
    const bool started = server.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Publish the sketch arrays.
    bank.addHolding(0, holdingValues, HR_COUNT);
    bank.addCoils(0, coilValues, COIL_COUNT);
    // 3) A rejected begin() (bad unit) leaves the server mute: show it.
    if (!started) {
        for (;;) { digitalWrite(LED_BUILTIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Serve the bus on every pass; never add delay() here.
    server.task();

    // Sketch -> master: publish the sensor once a second.
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        analogIn = static_cast<uint16_t>(analogRead(A0));
        seconds++;
    }
    // Master -> sketch: the master writes COIL0.
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);
}
