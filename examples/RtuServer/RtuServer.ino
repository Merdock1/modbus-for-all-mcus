/*
 * RtuServer — servidor Modbus RTU mínimo, pensado para aprender.
 *
 * Qué hace:
 *   Expone dos registros de retención (holding) y una bobina a un maestro RTU.
 *   El maestro puede leer/escribir con FC03/06/01/05/0F/10.
 *
 * Cableado típico (MAX485):
 *   Arduino/ESP32 TX -> DI, RX -> RO, DE/RE -> GPIO (MB_DE_PIN), A/B -> bus.
 *   Todos los equipos del bus deben compartir GND y terminación 120 ohm.
 *
 * USER SETTINGS (editar antes de flashear):
 *   MB_SERIAL, MB_BAUD, MB_UNIT y MB_DE_PIN.
 *
 * Nano/Uno:
 *   El banco usa 32 registros por defecto para dejar RAM al sketch.
 *   FC14/FC15 se compilan fuera en ATmega328P. Medido: ~1350 B estáticos
 *   para RTU; el resto queda para la lógica de usuario.
 *
 * Prueba: un maestro Modbus RTU en 9600 8N1, unidad 1, lee holding 0.
 */
// RTU server (slave) with two holding registers and one coil.
// AVR: Serial (pins 0/1). ESP32: Serial1 (16/17 by default). STM32: Serial1.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#if defined(ESP32)
// USER SETTINGS: editar los valores siguientes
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

modbus::RegisterBank bank;
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8N1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD);
#endif
    bank.add(modbus::holding(0), 1234);
    bank.add(modbus::holding(1), 5678);
    bank.add(modbus::coil(0), 0);
    server.begin();
}

void loop() {
    server.task();
}
