/*
 * GatewayRtuToTcp - RTU to TCP gateway.
 *
 * What it does:
 *   An RTU master on Serial1 (unit 1) is forwarded to a TCP server; the answer
 *   returns to the RTU master.
 *
 * USER SETTINGS: WiFi, UPSTREAM_IP/PORT, MB_SERIAL, MB_BAUD and MB_DE_PIN.
 * Route: gateway.addRoute(RTU unit, TCP unit).
 */
// Gateway: downstream RTU server <-> upstream TCP client.
// A Modbus RTU master talks to this device; requests are forwarded to a TCP server.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define UPSTREAM_IP IPAddress(192, 168, 1, 10)
#define UPSTREAM_PORT 502

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) GPIO16/17 are taken: choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif
#define MB_BAUD 9600
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

modbus::RtuPort rtu(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis, 1000);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    gateway.begin();
    tcp.connect(UPSTREAM_IP, UPSTREAM_PORT);
    gateway.addRoute(/*RTU unit=*/1, /*TCP unit=*/1);
}

void setup() {
    // 1) Configure the RTU UART (8E1).
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Join WiFi, then start the gateway and connect upstream.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Forward pending RTU and TCP traffic without blocking.
    gateway.task();
}
