// Battery E on the S3: Gateway TCP:502 <-> RTU on UART1 (GPIO16/17).
// The F411 slave is on A2/A3 at 9600 8E1, unit 1.
#include <Arduino.h>
#include <WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[S3-GW] "

#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600

// UART1 is opened in setup(), after the pins are known.
modbus::RtuPort upstream(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::TcpServer downstream(502);
modbus::Gateway gateway(downstream, upstream, millis, 500);

void setup() {
    upstream.setRxPin(MB_RX);
    upstream.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    // Policy: this firmware says which board it is, so a capture is readable
    // on its own.  A gateway has no register map of its own to stamp, so the
    // identity is the console tag plus this line.
    Serial.print(BOARD_TAG);
    Serial.print("boot, board id 0x");
    Serial.println(boardId(MODBUS_BOARD_S3), HEX);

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
    // Print the counters on demand: "s" on the console.  They separate a defect
    // in the MBAP state machine (protocolErrors, framingErrors) from a socket
    // that the platform closed underneath us (closes without a request).
    static char cmd = 0;
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == 's' || c == '\n' || c == '\r') {
            const modbus::PortStats& ds = downstream.stats();
            const modbus::PortStats& us = upstream.stats();
            Serial.print("TCP  rxB="); Serial.print(ds.rxBytes);
            Serial.print(" rxF="); Serial.print(ds.rxFrames);
            Serial.print(" proto="); Serial.print(ds.protocolErrors);
            Serial.print(" frame="); Serial.print(ds.framingErrors);
            Serial.print(" crc="); Serial.print(ds.crcErrors);
            Serial.print(" over="); Serial.print(ds.overrunErrors);
            Serial.print(" to="); Serial.print(ds.timeouts);
            Serial.print(" disc="); Serial.println(ds.disconnects);   // A9-2: closes nobody asked for
            Serial.print("RTU  rxB="); Serial.print(us.rxBytes);
            Serial.print(" rxF="); Serial.print(us.rxFrames);
            Serial.print(" proto="); Serial.print(us.protocolErrors);
            Serial.print(" frame="); Serial.print(us.framingErrors);
            Serial.print(" crc="); Serial.println(us.crcErrors);
        }
    }
    static uint32_t last = 0;
    if (millis() - last >= 10000) {
        last = millis();
        Serial.print(BOARD_TAG); Serial.print("rtu rx="); Serial.print(upstream.stats().rxFrames);
        Serial.print(" tx="); Serial.println(upstream.stats().txFrames);
    }
}
