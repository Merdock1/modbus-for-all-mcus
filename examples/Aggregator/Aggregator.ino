/*
 * Aggregator - many RTU slaves published as one TCP map.
 *
 * What it does:
 *   Polls RTU slaves and copies their holding registers into a local TCP
 *   server bank, so a SCADA reads a single map.
 *
 * The mirror is read-only.  It holds data that comes from the RTU slaves, and
 * the next poll would overwrite anything a SCADA wrote there; so a write to it
 * answers exception 02 (MODBUS Application Protocol V1.1b3, 4.3 and 7).  The
 * aggregator itself refreshes it with RegisterBank::update(), which is allowed
 * on a read-only block.  To change a value, write to the slave itself.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_RX/MB_TX (ESP32), MB_BAUD, MB_DE_PIN and
 * the addHolding() routes.
 * addHolding(client, RTU unit, from, localTo, count, intervalMs).
 *
 * Intended for ESP32/ESP8266, not 2 KB AVR boards.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: edit the following values
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) GPIO16/17 are taken: choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17
  #endif
#else
  #define MB_SERIAL Serial   // ESP8266: the only full UART (Serial1 is TX only)
#endif
#define MB_BAUD 9600
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1

modbus::TcpServer tcpServer(502);       // SCADA reads this map
uint16_t localValues[2] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks);
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client slave(rtu, millis, 1000);

modbus::Aggregator aggregator(local, millis);

bool online = false;   // true once startOnline() has run

// Everything that needs the network.  loop() calls it once, when WiFi is up.
void startOnline() {
    // Publish the local map that SCADA reads: read-only, see the note above.
    bank.addBlock(modbus::Area::Holding, 10, localValues, 2, modbus::BlockAccess::ReadOnly);
    // Poll slave 1, holding 0..1, mirror at local holding 10..11.
    aggregator.addHolding(slave, 1, 0, 10, 2, 1000);
    // Start the local server and the polling clients.
    aggregator.begin();
}

void setup() {
    // 1) Configure the RTU UART (8E1).
#if defined(ESP32)
    Serial.begin(115200);  // on ESP32 the USB port stays free for debug
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Join WiFi; the network part starts in loop().
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() goes on when it is up
}

void loop() {
    // No delay() and no waiting in setup(): the network part starts here, once.
    if (!online) {
        if (WiFi.status() != WL_CONNECTED) return;
        startOnline();
        online = true;
    }
    // Poll slaves, update the local map and serve TCP.
    aggregator.task();
}
