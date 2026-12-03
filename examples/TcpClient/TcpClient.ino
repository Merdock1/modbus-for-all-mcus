/*
 * TcpClient - Modbus/TCP master over WiFi (ESP8266/ESP32).
 *
 * What it does:
 *   Connects to a TCP server, reads holding register 0 every 500 ms and
 *   reconnects if the link is lost.  The loop never calls delay().
 *
 * USER SETTINGS: WiFi credentials, SERVER_IP, SERVER_PORT and SERVER_UNIT.
 * The standard Modbus/TCP port is 502.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define SERVER_IP IPAddress(192, 168, 1, 10)
#define SERVER_PORT 502
#define SERVER_UNIT 1
#define POLL_MS 500
#define LED_PIN LED_BUILTIN

modbus::TcpClient port;
modbus::Client client(port, millis, 1000);

// Keep result buffers alive until the callback/timeout (docs/API.md).
uint16_t value = 0;
bool lastOk = false;

void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);  // setup only
    // Start the client after the network is up; connect() runs in loop().
    client.begin();
}

void loop() {
    // Reconnect without blocking the rest of the sketch.
    if (!port.connected()) {
        port.connect(SERVER_IP, SERVER_PORT);
        lastOk = false;
    }
    // Complete pending transactions on every pass.
    client.task();

    // Start one read every POLL_MS.
    static uint32_t lastPoll = 0;
    if (millis() - lastPoll >= POLL_MS) {
        lastPoll = millis();
        if (!client.readHolding(SERVER_UNIT, 0, 1, &value, &onRead)) {
            lastOk = false;
        }
    }
    digitalWrite(LED_PIN, lastOk ? HIGH : LOW);
}
