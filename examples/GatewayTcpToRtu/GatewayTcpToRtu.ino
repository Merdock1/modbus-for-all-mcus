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
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif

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

modbus::TcpServer tcpServer(502);
modbus::RtuPort rtu(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Gateway gateway(tcpServer, rtu, millis, 1000);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    gateway.begin();
    gateway.addRoute(/*TCP unit=*/1, /*RTU unit=*/1);
}

void setup() {
    // 1) Configure the RTU UART (8E1).
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Join WiFi, then start the TCP server and the RTU client.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Serve TCP and serialize requests onto the RTU bus.
    gateway.task();
}
