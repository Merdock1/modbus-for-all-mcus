/*
 * TcpClient - Modbus/TCP master over WiFi (ESP8266/ESP32).
 *
 * What it does:
 *   Connects to a TCP server, reads holding register 0 every 500 ms and
 *   reconnects (at most every RECONNECT_MS) if the link is lost.  The loop
 *   never calls delay().
 *
 * USER SETTINGS: WiFi credentials, SERVER_IP, SERVER_PORT and SERVER_UNIT.
 * The standard Modbus/TCP port is 502.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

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
#define SERVER_IP IPAddress(192, 168, 1, 10)
#define SERVER_PORT 502
#define SERVER_UNIT 1
#define POLL_MS 500
#define RECONNECT_MS 2000
#define LED_PIN LED_BUILTIN

modbus::TcpClient port;
modbus::Client client(port, millis, 1000);

// Keep result buffers alive until the callback/timeout (docs/API.md).
uint16_t value = 0;
bool lastOk = false;

void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);
}

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    // Start the client after the network is up; connect() runs in loop().
    if (!client.begin()) {
        for (;;) { digitalWrite(LED_PIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Reconnect every RECONNECT_MS while the link is down.  connect() can block
    // for seconds on WiFi, so it must not be called on every pass.
    static uint32_t lastAttempt = 0;
    if (!port.connected() && millis() - lastAttempt >= RECONNECT_MS) {
        lastAttempt = millis();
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
