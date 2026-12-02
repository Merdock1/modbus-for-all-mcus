/*
 * TlsClient - Modbus over TLS (experimental), ESP32.
 *
 * What it does:
 *   Opens TLS on port 802, authenticates with a CA and a client certificate,
 *   then reads holding register 0. It never calls setInsecure().
 *
 * USER SETTINGS: WiFi, TLS_HOST, TLS_PORT, TLS_UNIT and the three certificates.
 * NEVER commit a private key; provision it on the device.
 *
 * Experimental: no OpenSSL handshake or X.509 role authorization is validated.
 */
// TLS client (MODBUS/TCP Security client side), ESP32.
// Port 802; replace the certificate placeholders with the provisioned CA and
// the client certificate/key. Never commit private keys.
#include <WiFi.h>
#include <time.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define TLS_HOST "modbus.example.local"
#define TLS_PORT 802
#define TLS_UNIT 1

static const char CA_CERT[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";
static const char CLIENT_CERT[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";
static const char CLIENT_KEY[] = "-----BEGIN PRIVATE KEY-----\nREPLACE_ME\n-----END PRIVATE KEY-----\n";

modbus::TlsClient tls;
modbus::Client client(tls, millis, 1000);
uint16_t value = 0;

void setup() {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    // Certificate validity is checked against the real clock.  A board that
    // boots at 1970 cannot validate the server certificate.
    configTime(0, 0, "pool.ntp.org");
    for (uint8_t i = 0; i < 20 && time(nullptr) < 1600000000; ++i) delay(500);
    tls.client().setCACert(CA_CERT);
    tls.client().setCertificate(CLIENT_CERT);
    tls.client().setPrivateKey(CLIENT_KEY);
    if (!tls.connect(TLS_HOST, TLS_PORT)) {
        Serial.println("TLS handshake failed");
    }
    client.begin();
}

void loop() {
    client.readHolding(TLS_UNIT, 0, 1, &value);
    client.task();
    delay(100);
}
