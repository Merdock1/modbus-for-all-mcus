/*
 * RtuServer - minimal Modbus RTU server for learning.
 *
 * What it does:
 *   Exposes two holding registers and one coil to an RTU master.
 *   Supports FC03/06, FC01/05 and the usual read/write functions.
 *
 * Wiring (MAX485):
 *   MCU TX -> DI, RX -> RO, DE/RE -> GPIO (MB_DE_PIN), A/B -> bus.
 *   All bus devices share GND and 120 ohm termination.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT and MB_DE_PIN below.
 *
 * Nano/Uno:
 *   32 holding registers by default; FC14/15 are compiled out on ATmega328P.
 *   Measured RTU server: about 664 B static, leaving room for the sketch.
 */
// RTU server (slave) with two holding registers and one coil.
// AVR: Serial (pins 0/1). ESP32: Serial1 (16/17 by default). STM32: Serial1.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#if defined(ESP32)
// USER SETTINGS: edit the following values
  #define MB_SERIAL Serial1
  #define MB_RX 16
  #define MB_TX 17
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif

#define MB_BAUD 9600
#define MB_UNIT 1
#define MB_DE_PIN -1

uint16_t holdingValues[2] = {1234, 5678};
uint16_t coilValues[1] = {0};
modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks, 2);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
#if defined(ESP32)
    // Modbus RTU uses 8 data bits, even parity, 1 stop bit (SL §2.5.1).
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 2);
    bank.addBlock(modbus::Area::Coil, 0, coilValues, 1);
    server.begin();
}

void loop() {
    server.task();
}
