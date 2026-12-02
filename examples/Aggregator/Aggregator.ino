/*
 * Aggregator - many RTU slaves published as one TCP map.
 *
 * What it does:
 *   Polls RTU slaves and copies their holding registers into a local TCP
 *   server bank, so a SCADA reads a single map.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_BAUD and the addHolding() routes.
 * addHolding(client, RTU unit, from, localTo, count, intervalMs).
 *
 * Intended for ESP32/ESP8266, not 2 KB AVR boards.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
modbus::TcpServer tcpServer(502);       // SCADA reads this map
uint16_t localValues[2] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(Serial1, -1, true, 9600);
modbus::Client slave(rtu, millis, 1000);

modbus::Aggregator aggregator(local, millis);

void setup() {
    Serial.begin(115200);
    Serial1.begin(9600, SERIAL_8E1);

    WiFi.begin("SSID", "PASSWORD");
    while (WiFi.status() != WL_CONNECTED) delay(200);

    bank.addBlock(modbus::Area::Holding, 10, localValues, 2);
    // Poll slave 1, holding 0..1, mirror at local holding 10..11.
    aggregator.addHolding(slave, 1, 0, 10, 2, 1000);
    aggregator.begin();
}

void loop() {
    aggregator.task();
}
