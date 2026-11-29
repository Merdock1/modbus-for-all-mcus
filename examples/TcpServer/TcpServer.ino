// TCP server (slave) on ESP8266/ESP32 WiFi.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"

modbus::TcpServer port(502);
modbus::RegisterBank bank;
modbus::Server server(port, bank, 0);

void setup() {
    bank.add(modbus::holding(0), 1234);
    bank.add(modbus::coil(0), 0);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    server.begin();
}

void loop() {
    server.task();
}
