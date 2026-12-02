/*
 * GatewayRtuToRtu - gateway between two RTU buses.
 *
 * What it does:
 *   Serial1 is the downstream RTU server; Serial2 is the upstream RTU master.
 *   Requires two UARTs (ESP32: Serial1 16/17, Serial2 25/26).
 *
 * USER SETTINGS: downstream/upstream pins and MB_BAUD.
 * Routes: addRoute(input unit, output unit).
 *
 * Not intended for AVR: use a board with two hardware UARTs.
 */
// Gateway: downstream RTU server <-> upstream RTU client.
// Requires two UARTs. On ESP32: Serial1 (server) and Serial2 (client).
// On AVR use AltSoftSerial/SoftwareSerial for the second port.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#if defined(ESP32)
  #define DOWN_SERIAL Serial1
  #define UP_SERIAL Serial2
  #define DOWN_RX 16
  #define DOWN_TX 17
  #define UP_RX 25
  #define UP_TX 26
#else
  #define DOWN_SERIAL Serial1
  #define UP_SERIAL Serial2
#endif
// USER SETTINGS: edit the following values
#define MB_BAUD 9600

modbus::RtuPort downstream(DOWN_SERIAL, -1, true, MB_BAUD);
modbus::RtuPort upstream(UP_SERIAL, -1, true, MB_BAUD);
modbus::Gateway gateway(downstream, upstream, millis, 1000);

void setup() {
#if defined(ESP32)
    DOWN_SERIAL.begin(MB_BAUD, SERIAL_8E1, DOWN_RX, DOWN_TX);
    UP_SERIAL.begin(MB_BAUD, SERIAL_8E1, UP_RX, UP_TX);
#else
    DOWN_SERIAL.begin(MB_BAUD, SERIAL_8E1);
    UP_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    gateway.begin();
    gateway.addRoute(/*downstream unit=*/1, /*upstream unit=*/1);
    gateway.addRoute(2, 2);
}

void loop() {
    gateway.task();
}
