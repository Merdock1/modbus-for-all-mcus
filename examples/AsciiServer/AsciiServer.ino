/*
 * AsciiServer - educational Modbus ASCII server.
 *
 * What it does:
 *   Answers an ASCII master with one holding register.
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
// ASCII server (slave). AVR: Serial; ESP32/STM32: Serial1.
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #define MB_RX 16
  #define MB_TX 17
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif
// USER SETTINGS: edit the following values
#define MB_BAUD 9600
#define MB_UNIT 1
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

uint16_t holdingValues[1] = {1234};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::AsciiPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    // 1) Configure the UART: Modbus ASCII is 7E1.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1);
#endif
    // 2) Publish the sketch's register array.
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 1);
    // 3) Start answering (nothing is served before begin()).
    server.begin();
}
void loop() {
    // Serve the bus on every pass; do not add delay() here.
    server.task();
}
