// Bench firmware: Arduino Nano as an RTU slave on its HARDWARE UART at 9600 8E1.
//
// D0 (RX) and D1 (TX) are shared with the USB bridge, so while this sketch runs
// the USB console is occupied by the Modbus line: talk to the board through the
// adapter wired to D0/D1.  The bootloader still works, so reflashing over USB
// brings the SoftwareSerial sketch back.
//
// HR0 carries the board identity (0xB001); the rest of the map matches nano_slave.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[NANO-HW] "

uint16_t hr[8], ir[4], coils[8], di[4];
modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
modbus::RtuPort port(Serial, -1, modbus::DePolarity::ActiveHigh, 9600);

modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(0);
    port.setTxPin(1);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    for (uint8_t i = 0; i < 8; i++) hr[i] = static_cast<uint16_t>(0x3000 + i);
    hr[0] = boardId(MODBUS_BOARD_NANO);
    for (uint8_t i = 0; i < 4; i++) ir[i] = static_cast<uint16_t>(0x4000 + i);
    for (uint8_t i = 0; i < 8; i++) coils[i] = 0;
    for (uint8_t i = 0; i < 4; i++) di[i] = 1;
    bank.addHolding(0, hr, 8);
    bank.addInputs(0, ir, 4);
    bank.addCoils(0, coils, 8);
    bank.addDiscretes(0, di, 4);
    // Hardware UART, 8E1: what a real installation uses.
    Serial.begin(9600, SERIAL_8E1);
    // The ATmega needs the transmitter settled before it can answer: measured
    // 0.1 s and 1 s after reset give no answer, 3 s does.  Wait for the line to
    // be quiet, then let the receiver settle, so a master that polls early is
    // not met with silence.
    delay(50);
    server.begin();
}

void loop() {
    server.task();
}
