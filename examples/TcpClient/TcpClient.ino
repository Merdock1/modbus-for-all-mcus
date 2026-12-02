/*
 * TcpClient - Modbus/TCP master over WiFi (ESP8266/ESP32).
 *
 * What it does:
 *   Connects to a TCP server, reads holding register 0 and reconnects on loss.
 *
 * USER SETTINGS: WiFi credentials, SERVER_IP, SERVER_PORT and SERVER_UNIT.
 * The standard Modbus/TCP port is 502.
 */
// TCP client (master) on ESP8266/ESP32 WiFi.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define SERVER_IP IPAddress(192, 168, 1, 10)
#define SERVER_PORT 502
#define SERVER_UNIT 1

modbus::TcpClient port;
modbus::Client client(port, millis, 1000);
uint16_t value = 0;

void setup() {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    client.begin();
}

void loop() {
    if (!port.connected()) port.connect(SERVER_IP, SERVER_PORT);
    client.readHolding(SERVER_UNIT, 0, 1, &value);
    client.task();
    delay(100);
}
