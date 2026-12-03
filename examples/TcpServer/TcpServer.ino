/*
 * TcpServer - Modbus/TCP server over WiFi (ESP8266/ESP32).
 *
 * What it does:
 *   Listens on port 502 and exposes one holding register and one coil.
 *   MBAP: transaction id, protocol 0, length, unit id.
 *
 * USER SETTINGS: WIFI_SSID and WIFI_PASSWORD.
 * Test with a Modbus/TCP client pointed at the ESP IP, port 502.
 *
 * This example is not intended for 2 KB AVR boards.
 */
// TCP server (slave) on ESP8266/ESP32 WiFi.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"

modbus::TcpServer port(502);
uint16_t holdingValues[1] = {1234};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server server(port, bank, 0);

void setup() {
    // 1) Publish the sketch's register array.
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 1);
    // 2) Join WiFi, then start listening on port 502.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    server.begin();
}

void loop() {
    // Accept connections and serve requests on every pass.
    server.task();
}
