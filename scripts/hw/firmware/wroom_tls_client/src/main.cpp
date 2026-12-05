// Battery: ESP32-WROOM as a Modbus/TCP-over-TLS CLIENT with mutual auth.
#include <Arduino.h>
#include <string.h>
#include <esp_log.h>
#include <WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>
#include "certs.h"
#include "board_id.h"

// Policy: this firmware says which board it is.  As a TLS *client* it has no
// register map of its own, so the identity is in the console tag and in the
// boot line; the server side records the client certificate CN as well.
#define BOARD_TAG "[WROOM-TLS] "
#if __has_include("modbus_epoch.h")
  #include "modbus_epoch.h"
#else
  #define MODBUS_BUILD_EPOCH 0UL
#endif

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
    Serial.print(BOARD_TAG);
    Serial.println("=== ESP32 Modbus TCP-over-TLS client (mutual auth) ===");
    Serial.print(BOARD_TAG); Serial.print("board id 0x"); Serial.println(boardId(MODBUS_BOARD_WROOM), HEX);
    // The TLS stack logs the exact reason a certificate is rejected; the Arduino
    // wrapper then returns a generic error, so the log is the only way to see it.
    esp_log_level_set("ssl_client", ESP_LOG_VERBOSE);
    esp_log_level_set("WiFiClientSecure", ESP_LOG_VERBOSE);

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
    // setInsecure().  Copy it to RAM: setCACert with a PROGMEM pointer works on
    // most ESP32 builds but leaves the TLS stack reading flash directly, and a
    // copy is 4 KB of heap that makes the failure mode impossible.
    static char caRam[4096], certRam[4096], keyRam[4096];
    strncpy(caRam, CA_CERT, sizeof(caRam) - 1);
    strncpy(certRam, CLIENT_CERT, sizeof(certRam) - 1);
    strncpy(keyRam, CLIENT_KEY, sizeof(keyRam) - 1);
    tls.client().setCACert(caRam);
    tls.client().setCertificate(certRam);
    tls.client().setPrivateKey(keyRam);

    Serial.print("rssi="); Serial.println(WiFi.RSSI());

    // X.509 validation needs a plausible clock: without it mbedTLS rejects every
    // certificate with -9984 before even looking at the chain.
    // X.509 validation needs a plausible clock.  Start from the epoch baked in
    // at build time (scripts/hw/set_clock.sh) so this never waits for NTP, then
    // let NTP refine it when the network offers one.
    if (MODBUS_BUILD_EPOCH != 0) {
        struct timeval tv;
        tv.tv_sec = static_cast<time_t>(MODBUS_BUILD_EPOCH);
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
    }
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    Serial.print("waiting for time");
    for (int i = 0; i < 60 && time(nullptr) < 1700000000; ++i) {
        delay(500);
        Serial.print('.');
    }
    Serial.println();
    time_t now = time(nullptr);
    struct tm utc;
    gmtime_r(&now, &utc);
    Serial.print("unix="); Serial.print(static_cast<long>(now));
    Serial.print(" utc="); Serial.print(utc.tm_year + 1900);
    Serial.print('-'); Serial.print(utc.tm_mon + 1);
    Serial.print('-'); Serial.print(utc.tm_mday);
    Serial.print(' '); Serial.print(utc.tm_hour);
    Serial.print(':'); Serial.println(utc.tm_min);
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
        Serial.print("connecting to "); Serial.print(SERVER_IP);
        Serial.print(":"); Serial.print(SERVER_PORT); Serial.println(" ...");
        const bool ok = tls.connect(SERVER_IP, SERVER_PORT);
        Serial.print("TLS connect="); Serial.print(ok ? 1 : 0);
        Serial.print(" handshake="); Serial.print(millis() - hs); Serial.println(" ms");
        if (ok) { up = true; Serial.print(BOARD_TAG); Serial.println("TLS session up"); }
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
