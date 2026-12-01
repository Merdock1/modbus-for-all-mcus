/*
 * AsciiClient — maestro Modbus ASCII educativo.
 *
 * Qué hace:
 *   Lee el registro holding 0 de la unidad 1.
 *   Sirve para comparar ASCII con RTU: mismo PDU, distinto framing.
 *
 * Cableado: MAX485/UART; usar 7E1 si el equipo remoto lo exige.
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_SLAVE.
 *
 * Nano: ~1328 B estáticos; queda poco margen, mantener el sketch simple.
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
// USER SETTINGS: editar los valores siguientes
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
