// Bench firmware: Arduino Nano RTU slave on SoftwareSerial D2/D3 (8N1).
//
// The map is fixed and never written by the sketch: a battery that finds a
// register changing on its own cannot tell its own write from a foreign one.
// HR0..HR7 = 0x3000+i, IR0..IR3 = 0x4000+i, 8 coils, 4 discrete inputs (1).
#include <Arduino.h>
#include <SoftwareSerial.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[NANO] "

#define MB_RX 2
#define MB_TX 3

SoftwareSerial bus(MB_RX, MB_TX);
uint16_t hr[8], ir[4], coils[8], di[4];
modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
modbus::RtuPort port(bus, -1, modbus::DePolarity::ActiveHigh, 9600);

modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    for (uint8_t i = 0; i < 8; i++) hr[i] = static_cast<uint16_t>(0x3000 + i);
    hr[0] = boardId(MODBUS_BOARD_NANO);
    for (uint8_t i = 0; i < 4; i++) ir[i] = static_cast<uint16_t>(0x4000 + i);
    for (uint8_t i = 0; i < 8; i++) coils[i] = 0;
    for (uint8_t i = 0; i < 4; i++) di[i] = 1;
    bank.addHolding(0, hr, 8);
    bank.addInputs(0, ir, 4);
    bank.addCoils(0, coils, 8);
    bank.addDiscretes(0, di, 4);
    bus.begin(9600);
    server.begin();
}

void loop() {
    server.task();
}
