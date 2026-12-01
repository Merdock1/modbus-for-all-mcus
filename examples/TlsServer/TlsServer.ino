/*
 * TlsServer — servidor Modbus/TLS con mTLS (ESP8266 BearSSL, experimental).
 *
 * Qué hace:
 *   Escucha TLS en 802, exige certificado de cliente y expone holding 0.
 *   El servidor presenta su certificado y valida al cliente contra CLIENT_CA.
 *
 * USER SETTINGS: WiFi, TLS_PORT, TLS_UNIT, SERVER_CERT, SERVER_KEY, CLIENT_CA.
 * No commitear la clave privada. Provisionarla en el dispositivo.
 *
 * Estado: experimental; falta autorización por rol y prueba OpenSSL.
 */
// TLS server (MODBUS/TCP Security server side), ESP8266 BearSSL.
// Requires a server certificate/key and a client CA for mutual authentication.
// Replace the placeholders; never commit private keys.
#include <ESP8266WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

// USER SETTINGS: editar los valores siguientes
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

modbus::TlsServer tlsServer(TLS_PORT);
modbus::RegisterBank bank;
modbus::Server server(tlsServer, bank, TLS_UNIT);

void setup() {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    tlsServer.server().setRSACert(&serverCert, &serverKey);
    tlsServer.server().setClientTrustAnchor(&clientCA);
    tlsServer.server().setSSLVersion(BR_TLS12, BR_TLS12);
    bank.add(modbus::holding(0), 1234);
    server.begin();
}

void loop() { server.task(); }
