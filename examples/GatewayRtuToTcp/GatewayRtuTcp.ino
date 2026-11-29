#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

modbus::RtuPort rtu(Serial1, /*dePin=*/-1, true, 9600);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis, 1000);

void setup() {
    Serial.begin(115200);
    Serial1.begin(9600, SERIAL_8N1);
    rtu.begin();

    WiFi.begin("SSID", "PASSWORD");
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    if (!tcp.connect(IPAddress(192, 168, 1, 10), 502)) {
        Serial.println("upstream TCP connect failed");
    }
    gateway.addRoute(/*RTU unit=*/1, /*TCP unit=*/1);
    gateway.addRoute(2, 2);
}

void loop() {
    gateway.task();
}
