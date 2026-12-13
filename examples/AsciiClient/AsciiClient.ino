/*
 * AsciiClient - educational Modbus ASCII master.
 *
 * What it does:
 *   Reads holding register 0 from unit 1 every 500 ms, showing the ASCII frame
 *   format and a non-blocking polling loop.
 *
 * Wiring (RS-485):
 *   MCU TX -> DI, RX -> RO, A/B -> bus, GND.
 *   MB_DE_PIN = -1 for an auto-direction module; n for MAX485 DE/RE.
 *   Modbus ASCII uses 7 data bits, even parity, 1 stop bit.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_SLAVE and MB_DE_PIN.
 *
 * Nano: about 996 B static; the sketch must stay small.
 */
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>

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
#define MB_SLAVE 1
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1
#define POLL_MS 500
#define LED_PIN LED_BUILTIN

modbus::AsciiPort port(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client client(port, millis, 1000);

// These buffers must outlive the asynchronous request (see docs/API.md).
uint16_t value = 0;
bool lastOk = false;

void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
    // ASCII requires 7 data bits, even parity, 1 stop bit.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1);
#endif
    if (!port.begin()) {
        // The port could not start: blink and stop, instead of polling forever.
        for (;;) { digitalWrite(LED_PIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Process the answer/timeout on every pass; never block the loop.
    client.task();

    // Start one request every POLL_MS.
    static uint32_t lastPoll = 0;
    if (millis() - lastPoll >= POLL_MS) {
        lastPoll = millis();
        if (!client.readHolding(MB_SLAVE, 0, 1, &value, &onRead)) {
            lastOk = false;
        }
    }
    digitalWrite(LED_PIN, lastOk ? HIGH : LOW);
}
