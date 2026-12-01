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
#define MB_BAUD 9600
#define MB_UNIT 1

modbus::RegisterBank bank;
modbus::AsciiPort port(MB_SERIAL, -1, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8N1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD);
#endif
    bank.add(modbus::holding(0), 1234);
    server.begin();
}
void loop() { server.task(); }
