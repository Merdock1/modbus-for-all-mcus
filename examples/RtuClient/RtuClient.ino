/*
 * RtuClient — maestro Modbus RTU mínimo.
 *
 * Qué hace:
 *   Lee el registro holding 0 de la unidad 1 y lo deja en `value`.
 *   El resultado real se consulta con el callback o client.lastError();
 *   este ejemplo prioriza que se vea el flujo, no imprimir por Serial.
 *
 * Cableado: igual que RtuServer (MAX485, DE/RE, A/B, GND).
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_SLAVE, MB_DE_PIN.
 *
 * Nano: ~1470 B estáticos con RTU; el sketch de usuario debe ser pequeño.
 * Añadir impresión por Serial consume RAM/flash adicional.
 */
// RTU client (master) for one holding register.
// AVR: Serial (pins 0/1) or any Stream. ESP32: Serial1. STM32: Serial1.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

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
#define MB_DE_PIN -1

modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Client client(port, millis, 1000);
uint16_t value = 0;

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8N1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD);
#endif
    port.begin();
}

void loop() {
    client.readHolding(MB_SLAVE, 0, 1, &value);
    client.task();
    delay(100);
}
