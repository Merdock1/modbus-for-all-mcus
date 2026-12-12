/*
 * AsciiServer - educational Modbus ASCII server.
 *
 * What it does:
 *   Answers an ASCII master with two named holding registers (HR0 = analog
 *   input, HR1 = seconds) and one LED coil.
 *   Frame: ':' + hex ADU + LRC + CR + end delimiter (LF by default).
 *
 * Wiring:
 *   MB_DE_PIN = -1 for an auto-direction module (only TX/RX/VCC/GND).
 *   MB_DE_PIN = n for MAX485 with DE and /RE tied to GPIO n.
 * Classic Modbus ASCII uses 7 data bits, even parity, 1 stop bit.
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT and MB_DE_PIN.
 *
 * Nano/Uno:
 *   AsciiPort streams into one Frame (no 512/256 B scratch buffers).
 *   Measured: about 676 B static for the server.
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

// One name per register; the first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SECONDS, HR_COUNT };
enum : uint16_t { COIL_LED, COIL_COUNT };

uint16_t holdingValues[HR_COUNT];
uint16_t coilValues[COIL_COUNT];

// Named variables: each one IS the register (same memory, no copy).
uint16_t& analogIn = holdingValues[HR_ANALOG_IN];
uint16_t& seconds  = holdingValues[HR_SECONDS];
modbus::Coil led(coilValues[COIL_LED]);

modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks);
modbus::AsciiPort port(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Configure the UART (Modbus ASCII is 7E1) and start answering.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
    const bool started = server.begin();
#else
    const bool started = server.begin(MB_BAUD, SERIAL_7E1);
#endif
    // 2) Publish the sketch arrays.
    bank.addHolding(0, holdingValues, HR_COUNT);
    bank.addCoils(0, coilValues, COIL_COUNT);
    // 3) A rejected begin() leaves the server mute: show it.
    if (!started) {
        for (;;) { digitalWrite(LED_BUILTIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Serve the bus on every pass; do not add delay() here.
    server.task();
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        analogIn = static_cast<uint16_t>(analogRead(A0));
        seconds++;
    }
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);
}
