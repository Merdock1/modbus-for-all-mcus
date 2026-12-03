/*
 * GatewayTcpToRtu - TCP to RTU gateway.
 *
 * What it does:
 *   Listens for Modbus/TCP on 502, forwards to the RTU bus and serializes
 *   concurrent TCP requests in a FIFO.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_BAUD and MB_DE_PIN.
 * Route: gateway.addRoute(TCP unit, RTU unit).
 */
// Gateway: downstream TCP server <-> upstream RTU client.
// A SCADA TCP master reaches RTU slaves through this device.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"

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
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

modbus::TcpServer tcpServer(502);
modbus::RtuPort rtu(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Gateway gateway(tcpServer, rtu, millis, 1000);

void setup() {
    // 1) Configure the RTU UART (8E1).
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Join WiFi, then start the TCP server and the RTU client.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    gateway.addRoute(/*TCP unit=*/1, /*RTU unit=*/1);
}

void loop() {
    // Serve TCP and serialize requests onto the RTU bus.
    gateway.task();
}
