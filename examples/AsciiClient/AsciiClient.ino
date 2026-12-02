/*
 * AsciiClient - educational Modbus ASCII master.
 *
 * What it does:
 *   Reads holding register 0 from unit 1, showing the ASCII framing.
 *
 * Wiring: MAX485/UART; use 7E1 if the remote device requires it.
 * USER SETTINGS: MB_SERIAL, MB_BAUD and MB_SLAVE.
 *
 * Nano: about 1234 B static; the sketch must stay small.
 */
// ASCII client (master). AVR: Serial; ESP32/STM32: Serial1.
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
#define MB_SLAVE 1

modbus::AsciiPort port(MB_SERIAL, -1, true, MB_BAUD);
modbus::Client client(port, millis, 1000);
uint16_t value = 0;

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1);
#endif
    port.begin();
}
void loop() {
    client.readHolding(MB_SLAVE, 0, 1, &value);
    client.task();
    delay(100);
}
