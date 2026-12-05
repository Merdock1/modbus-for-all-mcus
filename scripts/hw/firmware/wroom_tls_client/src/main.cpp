// Battery: ESP32-WROOM as a Modbus/TCP-over-TLS CLIENT with mutual auth.
#include <Arduino.h>
#include <WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>
#include "certs.h"

#define SERVER_IP "192.168.1.21"
#define SERVER_PORT 1802
#define UNIT 1

modbus::TlsClient tls;          // the Port (TLS transport)
modbus::Client client(tls, millis, 5000);   // the Modbus client on top
uint16_t values[4] = {0, 0, 0, 0};
volatile bool answered = false;
volatile int lastResult = 0;
uint32_t polls = 0, good = 0, bad = 0;

void onDone(void*, modbus::Result result, const modbus::Frame&) {
    lastResult = static_cast<int>(result);
    answered = true;
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println();
    Serial.println("=== ESP32 Modbus TCP-over-TLS client (mutual auth) ===");

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    const uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) delay(300);
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WIFI_FAIL");
        return;
    }
    Serial.print("ip="); Serial.println(WiFi.localIP());

    // The certificate material comes from the sketch: the library never calls
    // setInsecure().
    tls.client().setCACert(CA_CERT);
    tls.client().setCertificate(CLIENT_CERT);
    tls.client().setPrivateKey(CLIENT_KEY);

    Serial.print("rssi="); Serial.println(WiFi.RSSI());
    Serial.print("gateway="); Serial.println(WiFi.gatewayIP());
    Serial.print("server="); Serial.print(SERVER_IP);
    Serial.print(":"); Serial.println(SERVER_PORT);
    client.begin();
}

void loop() {
    client.task();

    static uint32_t lastPoll = 0;
    static bool busy = false;
    if (answered) {
        answered = false;
        busy = false;
        if (lastResult == 0) {
            ++good;
        } else {
            ++bad;
        }
        Serial.print("result="); Serial.print(lastResult);
        Serial.print(" HR0=0x"); Serial.print(values[0], HEX);
        Serial.print(" HR1=0x"); Serial.print(values[1], HEX);
        Serial.print(" ok="); Serial.print(good);
        Serial.print(" bad="); Serial.println(bad);
    }
    // Retry the TLS connection every 5 s until it is up.
    static bool up = false;
    static uint32_t lastTry = 0;
    static uint32_t lastBeat = 0;
    if (millis() - lastBeat >= 5000) {
        lastBeat = millis();
        Serial.print("ip="); Serial.print(WiFi.localIP());
        Serial.print(" gw="); Serial.print(WiFi.gatewayIP());
        Serial.print(" rssi="); Serial.println(WiFi.RSSI());
    }
    if (!up && millis() - lastTry >= 5000) {
        lastTry = millis();
        const uint32_t hs = millis();
        const bool ok = tls.connect(SERVER_IP, SERVER_PORT);
        Serial.print("TLS connect="); Serial.print(ok ? 1 : 0);
        Serial.print(" handshake="); Serial.print(millis() - hs); Serial.println(" ms");
        if (ok) { up = true; Serial.println("TLS session up"); }
    }
    if (!up) return;
    if (!busy && tls.connected() && millis() - lastPoll >= 2000) {
        lastPoll = millis();
        if (client.readHolding(UNIT, 0, 4, values, &onDone)) {
            busy = true;
            ++polls;
        }
    }
}
