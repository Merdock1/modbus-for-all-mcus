/*
 * Aggregator — varios esclavos RTU publicados como un solo mapa TCP.
 *
 * Qué hace:
 *   Consulta periódicamente a los esclavos RTU y copia sus holding registers
 *   al banco de un servidor TCP local. Un SCADA lee un único mapa.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_BAUD y las rutas addHolding().
 * addHolding(cliente, unidadRTU, desde, haciaLocal, cantidad, períodoMs).
 *
 * Memoria: pensado para ESP32/ESP8266, no para AVR de 2 KB.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
modbus::TcpServer tcpServer(502);       // SCADA reads this map
modbus::RegisterBank bank;
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(Serial1, -1, true, 9600);
modbus::Client slave(rtu, millis, 1000);

modbus::Aggregator aggregator(local, millis);

void setup() {
    Serial.begin(115200);
    Serial1.begin(9600, SERIAL_8N1);

    WiFi.begin("SSID", "PASSWORD");
    while (WiFi.status() != WL_CONNECTED) delay(200);

    // Poll slave 1, holding 0..1, mirror at local holding 10..11.
    aggregator.addHolding(slave, 1, 0, 10, 2, 1000);
    aggregator.begin();
}

void loop() {
    aggregator.task();
}
