/*
 * AsciiServer - educational Modbus ASCII server.
 *
 * What it does:
 *   Answers an ASCII master with one holding register.
 *   Frame: ':' + hex ADU + LRC + CR + end delimiter (LF by default).
 *
 * Wiring: MAX485 or direct UART; classic ASCII uses 7E1.
 * USER SETTINGS: MB_SERIAL, MB_BAUD and MB_UNIT.
 *
 * Nano/Uno:
 *   AsciiPort streams into one Frame (no 512/256 B scratch buffers).
 *   Measured: about 908 B static for the server.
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

uint16_t holdingValues[1] = {1234};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::AsciiPort port(MB_SERIAL, -1, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1);
#endif
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 1);
    server.begin();
}
void loop() { server.task(); }
