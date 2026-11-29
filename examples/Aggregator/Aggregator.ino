#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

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
