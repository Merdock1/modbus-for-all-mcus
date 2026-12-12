/*
 * TlsClient - Modbus over TLS (experimental), ESP32.
 *
 * What it does:
 *   Opens TLS on port 802 with a CA and a client certificate, then reads
 *   holding register 0 every 500 ms without blocking the loop.
 *   It never calls setInsecure().
 *
 * USER SETTINGS: WiFi, TLS_HOST, TLS_PORT, TLS_UNIT and the three certificates.
 * NEVER commit a private key; provision it on the device.
 *
 * Experimental: no OpenSSL handshake or X.509 role authorization is validated.
 */
#include <WiFi.h>
#include <time.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS: edit the following values
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TLS_HOST "modbus.example.local"
#define TLS_PORT 802
#define TLS_UNIT 1
#define POLL_MS 500
#define LED_PIN LED_BUILTIN

static const char CA_CERT[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";
static const char CLIENT_CERT[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";
static const char CLIENT_KEY[] = "-----BEGIN PRIVATE KEY-----\nREPLACE_ME\n-----END PRIVATE KEY-----\n";

modbus::TlsClient tls;
modbus::Client client(tls, millis, 1000);

// Keep result buffers alive until the callback/timeout (docs/API.md).
uint16_t value = 0;
bool lastOk = false;

void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);
}

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    tls.client().setCACert(CA_CERT);
    tls.client().setCertificate(CLIENT_CERT);
    tls.client().setPrivateKey(CLIENT_KEY);
    // Handshake once.  This call can take seconds: it is the one long wait left, and it
    // is inside the TLS library, not a delay().
    if (!tls.connect(TLS_HOST, TLS_PORT)) {
        Serial.println("TLS handshake failed");
    }
    client.begin();
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): WiFi first, then the clock (a board that boots
    // at 1970 cannot validate a certificate; give up waiting after 10 s), then the network
    // part, once.
    static uint8_t stage = 0;
    static uint32_t since = 0;
    if (stage == 0) {
        if (WiFi.status() != WL_CONNECTED) return;
        configTime(0, 0, "pool.ntp.org");
        since = millis();
        stage = 1;
    }
    if (stage == 1) {
        if (time(nullptr) < 1600000000 && millis() - since < 10000) return;
        startOnline();
        online = true;
        stage = 2;
    }
    // Complete pending transactions/timeouts on every pass.
    client.task();

    // Only start a request while the TLS session is up.
    static uint32_t lastPoll = 0;
    if (tls.connected() && millis() - lastPoll >= POLL_MS) {
        lastPoll = millis();
        if (!client.readHolding(TLS_UNIT, 0, 1, &value, &onRead)) {
            lastOk = false;
        }
    }
    digitalWrite(LED_PIN, lastOk ? HIGH : LOW);
}
