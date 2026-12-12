/*
 * GatewayTcpToTcp - gateway between two Modbus/TCP networks.
 *
 * What it does:
 *   Listens on 502 and forwards to a remote TCP server, preserving the
 *   transaction id for the correct response socket.
 *
 * USER SETTINGS: WiFi, UPSTREAM_IP and UPSTREAM_PORT.
 * Routes: addRoute(input unit, output unit).
 */
// Gateway: downstream TCP server <-> upstream TCP client.
#include <modbus/Modbus.h>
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

modbus::TcpServer downstream(502);
modbus::TcpClient upstream;
modbus::Gateway gateway(downstream, upstream, millis, 1000);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    // 2) Start the listening server, connect upstream and add routes.
    gateway.begin();
    upstream.connect(UPSTREAM_IP, UPSTREAM_PORT);
    gateway.addRoute(/*downstream unit=*/1, /*upstream unit=*/1);
    gateway.addRoute(2, 2);
}

void setup() {
    // 1) Join WiFi before opening sockets.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Forward transactions between both TCP networks.
    gateway.task();
}
