/*
 * TcpServer - Modbus/TCP server over WiFi (ESP8266/ESP32).
 *
 * What it does:
 *   Listens on port 502 and publishes two named holding registers
 *   (HR0 = analog input, HR1 = seconds) and one LED coil.
 *   MBAP: transaction id, protocol 0, length, unit id.
 *
 * USER SETTINGS: WIFI_SSID and WIFI_PASSWORD.
 * Test with a Modbus/TCP client pointed at the ESP IP, port 502.
 *
 * This example is not intended for 2 KB AVR boards.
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

// One name per register; the first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SECONDS, HR_COUNT };
enum : uint16_t { COIL_LED, COIL_COUNT };

uint16_t holdingValues[HR_COUNT];
uint16_t coilValues[COIL_COUNT];

uint16_t& analogIn = holdingValues[HR_ANALOG_IN];
uint16_t& seconds  = holdingValues[HR_SECONDS];
modbus::Coil led(coilValues[COIL_LED]);

modbus::TcpServer port(502);
modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks);
modbus::Server server(port, bank, 0);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    server.begin();
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Publish the sketch arrays.
    bank.addHolding(0, holdingValues, HR_COUNT);
    bank.addCoils(0, coilValues, COIL_COUNT);
    // 2) Join WiFi, then start listening on port 502.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Accept connections and serve requests on every pass.
    server.task();
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        analogIn = static_cast<uint16_t>(analogRead(A0));
        seconds++;
    }
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);
}
