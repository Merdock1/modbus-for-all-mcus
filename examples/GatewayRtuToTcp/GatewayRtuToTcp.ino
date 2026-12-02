/*
 * GatewayRtuToTcp - RTU to TCP gateway.
 *
 * What it does:
 *   An RTU master on Serial1 (unit 1) is forwarded to a TCP server; the answer
 *   returns to the RTU master.
 *
 * USER SETTINGS: WiFi, UPSTREAM_IP/PORT, MB_SERIAL and MB_BAUD.
 * Route: gateway.addRoute(RTU unit, TCP unit).
 */
// Gateway: downstream RTU server <-> upstream TCP client.
// A Modbus RTU master talks to this device; requests are forwarded to a TCP server.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define UPSTREAM_IP IPAddress(192, 168, 1, 10)
#define UPSTREAM_PORT 502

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

modbus::RtuPort rtu(MB_SERIAL, -1, true, MB_BAUD);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis, 1000);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    tcp.connect(UPSTREAM_IP, UPSTREAM_PORT);
    gateway.addRoute(/*RTU unit=*/1, /*TCP unit=*/1);
}

void loop() {
    gateway.task();
}
