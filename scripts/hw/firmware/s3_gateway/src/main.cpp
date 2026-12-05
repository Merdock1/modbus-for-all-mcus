// Battery E on the S3: Gateway TCP:502 <-> RTU on UART1 (GPIO16/17).
// The F411 slave is on A2/A3 at 9600 8E1, unit 1.
#include <Arduino.h>
#include <WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>
#include <modbus/RtuPort.h>

#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600

// UART1 is opened in setup(), after the pins are known.
modbus::RtuPort upstream(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::TcpServer downstream(502);
modbus::Gateway gateway(downstream, upstream, millis, 500);

void setup() {
    Serial.begin(115200);
    delay(1200);
    Serial.println();
    Serial.begin(115200);

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) delay(300);
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WIFI_FAIL");
        return;
    }
    Serial.print("WIFI_OK ip="); Serial.println(WiFi.localIP());

    // Network stack is up: open the UART and the listening socket now.
    Serial1.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    const bool ok = gateway.begin();
    Serial.print("gateway.begin="); Serial.print(ok ? 1 : 0);
    Serial.print(" route 1->1="); Serial.println(gateway.addRoute(1, 1) ? 1 : 0);
    Serial.println("gateway TCP:502 -> RTU ready");
}

void loop() {
    gateway.task();
    static uint32_t last = 0;
    if (millis() - last >= 5000) {
        last = millis();
        Serial.print("rtu rx="); Serial.print(upstream.stats().rxFrames);
        Serial.print(" tx="); Serial.println(upstream.stats().txFrames);
    }
}
