/*
 * RtuServer - minimal Modbus RTU server for learning.
 *
 * What it does:
 *   Exposes two holding registers and one coil to an RTU master.
 *   Supports FC03/06, FC01/05 and the usual read/write functions.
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
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

uint16_t holdingValues[2] = {1234, 5678};
uint16_t coilValues[1] = {0};
modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks, 2);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    // 1) Configure the UART: Modbus RTU default is 8E1.
#if defined(ESP32)
    // Modbus RTU uses 8 data bits, even parity, 1 stop bit (SL §2.5.1).
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Publish the arrays the master will read/write.
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 2);
    bank.addBlock(modbus::Area::Coil, 0, coilValues, 1);
    // 3) Start answering; begin() validates the unit and opens the port.
    server.begin();
}

void loop() {
    // Serve the bus on every pass; do not add delay() here.
    server.task();
}
