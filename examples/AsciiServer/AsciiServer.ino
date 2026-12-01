/*
 * AsciiServer — servidor Modbus ASCII educativo.
 *
 * Qué hace:
 *   Responde a un maestro ASCII con un registro holding.
 *   Trama: ':' + hexadecimal + LRC + CR + delimitador final (LF por defecto).
 *
 * Cableado: MAX485 o UART directa; ASCII clásico usa 7E1, 19200 o 9600.
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT.
 *
 * Nano/Uno:
 *   AsciiPort decodifica en streaming, sin buffers de 512/256 B.
 *   Medido: ~1114 B estáticos en el servidor; entra en 2 KB.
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
// USER SETTINGS: editar los valores siguientes
#define MB_BAUD 9600
#define MB_UNIT 1

modbus::RegisterBank bank;
modbus::AsciiPort port(MB_SERIAL, -1, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_7E1);
#endif
    bank.add(modbus::holding(0), 1234);
    server.begin();
}
void loop() { server.task(); }
