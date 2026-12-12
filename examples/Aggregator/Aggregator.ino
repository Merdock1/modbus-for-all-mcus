/*
 * Aggregator - many RTU slaves published as one TCP map.
 *
 * What it does:
 *   Polls RTU slaves and copies their holding registers into a local TCP
 *   server bank, so a SCADA reads a single map.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_BAUD, MB_DE_PIN and the addHolding() routes.
 * addHolding(client, RTU unit, from, localTo, count, intervalMs).
 *
 * Intended for ESP32/ESP8266, not 2 KB AVR boards.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1
modbus::TcpServer tcpServer(502);       // SCADA reads this map
uint16_t localValues[2] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(Serial1, MB_DE_PIN, true, 9600);
modbus::Client slave(rtu, millis, 1000);

modbus::Aggregator aggregator(local, millis);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    // Publish the local map that SCADA reads.
    bank.addBlock(modbus::Area::Holding, 10, localValues, 2);
    // Poll slave 1, holding 0..1, mirror at local holding 10..11.
    aggregator.addHolding(slave, 1, 0, 10, 2, 1000);
    // Start the local server and the polling clients.
    aggregator.begin();
}

void setup() {
    // Serial is for debug only; Serial1 is the RS-485 Modbus bus.
    Serial.begin(115200);
    Serial1.begin(9600, SERIAL_8E1);

    WiFi.begin("SSID", "PASSWORD");  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Poll slaves, update the local map and serve TCP.
    aggregator.task();
}
