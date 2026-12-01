/*
 * TcpClient — maestro Modbus/TCP sobre WiFi (ESP8266/ESP32).
 *
 * Qué hace:
 *   Se conecta a un servidor TCP, lee holding 0 y reintenta la conexión.
 *
 * USER SETTINGS: WIFI_SSID, WIFI_PASSWORD, SERVER_IP, SERVER_PORT, SERVER_UNIT.
 * El puerto estándar Modbus/TCP es 502.
 */
// TCP client (master) on ESP8266/ESP32 WiFi.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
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
