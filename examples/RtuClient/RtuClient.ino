/*
 * RtuClient - minimal Modbus RTU master.
 *
 * What it does:
 *   Reads holding register 0 from unit 1 into `value`.
 *   Inspect client.lastError()/callback for the result; this example keeps the
 *   loop small and does not print from the Modbus UART.
 *
 * Wiring: RS-485 MAX485, DE/RE, A/B and GND.
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_SLAVE and MB_DE_PIN.
 *
 * Nano: about 979 B static; keep application code small.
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

// USER SETTINGS: edit the following values
#define MB_BAUD 9600
#define MB_SLAVE 1
#define MB_DE_PIN -1

modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Client client(port, millis, 1000);
uint16_t value = 0;

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    port.begin();
}

void loop() {
    client.readHolding(MB_SLAVE, 0, 1, &value);
    client.task();
    delay(100);
}
