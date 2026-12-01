/*
 * TlsClient — cliente Modbus sobre TLS (MODBUS/TCP Security, experimental).
 *
 * Qué hace:
 *   Abre TLS en el puerto 802, se autentica con CA y certificado de cliente,
 *   y lee holding 0. NO usa setInsecure(): las credenciales son obligatorias.
 *
 * USER SETTINGS: WiFi, TLS_HOST, TLS_PORT, TLS_UNIT y los tres certificados.
 * IMPORTANTE: no commitear claves privadas; provisionarlas en el dispositivo.
 *
 * Estado: experimental. El handshake real con OpenSSL y la autorización por
 * rol X.509 todavía no están validados; no usar en producción.
 */
// TLS client (MODBUS/TCP Security client side), ESP32.
// Port 802; replace the certificate placeholders with the provisioned CA and
// the client certificate/key. Never commit private keys.
#include <WiFi.h>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

// USER SETTINGS: editar los valores siguientes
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
