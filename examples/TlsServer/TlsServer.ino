/*
 * TlsServer - Modbus/TLS mTLS server (experimental), ESP8266 BearSSL.
 *
 * What it does:
 *   Listens on 802, requires a client certificate and exposes one register.
 *
 * USER SETTINGS: WiFi, TLS_PORT, TLS_UNIT, SERVER_CERT, SERVER_KEY, CLIENT_CA.
 * Never commit the private key. Provision it on the device.
 *
 * Experimental: role authorization and an OpenSSL peer test are pending.
 */
// TLS server (MODBUS/TCP Security server side), ESP8266 BearSSL.
// Requires a server certificate/key and a client CA for mutual authentication.
// Replace the placeholders; never commit private keys.
#include <ESP8266WiFi.h>
#include <time.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define TLS_PORT 802
#define TLS_UNIT 1

static const char SERVER_CERT[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";
static const char SERVER_KEY[] = "-----BEGIN PRIVATE KEY-----\nREPLACE_ME\n-----END PRIVATE KEY-----\n";
static const char CLIENT_CA[] = "-----BEGIN CERTIFICATE-----\nREPLACE_ME\n-----END CERTIFICATE-----\n";

BearSSL::X509List serverCert(SERVER_CERT);
BearSSL::PrivateKey serverKey(SERVER_KEY);
BearSSL::X509List clientCA(CLIENT_CA);

// One name per register; the first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SECONDS, HR_COUNT };
uint16_t holdingValues[HR_COUNT] = {0, 0};
uint16_t& analogIn = holdingValues[HR_ANALOG_IN];
uint16_t& seconds  = holdingValues[HR_SECONDS];

modbus::TlsServer tlsServer(TLS_PORT);
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server server(tlsServer, bank, TLS_UNIT);

void setup() {
    // 1) Join WiFi and sync the clock for certificate validity.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    // Mutual TLS validates the client certificate dates; sync the clock first.
    configTime(0, 0, "pool.ntp.org");
    for (uint8_t i = 0; i < 20 && time(nullptr) < 1600000000; ++i) delay(500);
    // 2) Configure the server certificate and require a client certificate.
    tlsServer.server().setRSACert(&serverCert, &serverKey);
    tlsServer.server().setClientTrustAnchor(&clientCA);
    tlsServer.server().setSSLVersion(BR_TLS12, BR_TLS12);
    // 3) Publish the register and start listening on port 802.
    bank.addHolding(0, holdingValues, HR_COUNT);
    server.begin();
}

void loop() {
    // Accept TLS sessions and serve requests.
    server.task();
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        analogIn = static_cast<uint16_t>(analogRead(A0));
        seconds++;
    }
}
