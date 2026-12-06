// Bench firmware: ESP32-WROOM as a Modbus ASCII slave on UART1 (GPIO16/17).
//
// ASCII framing is ':' + hex ADU + LRC + CR.  Classic Modbus ASCII uses 7 data
// bits, even parity, 1 stop bit; the serial monitor of a PC adapter usually
// cannot do 7 bits, so this sketch runs 8E1 and documents why.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>
#include "board_id.h"

#define BOARD_TAG "[WROOM-ASCII] "
#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600

uint16_t hr[8], ir[4], coils[8], di[4];
modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
// dePin = -1: the XY-K485 module switches direction on its own.
modbus::AsciiPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG);
    Serial.println("boot");
    for (uint8_t i = 0; i < 8; i++) hr[i] = static_cast<uint16_t>(0x3000 + i);
    hr[0] = boardId(MODBUS_BOARD_WROOM);
    for (uint8_t i = 0; i < 4; i++) ir[i] = static_cast<uint16_t>(0x4000 + i);
    for (uint8_t i = 0; i < 8; i++) coils[i] = 0;
    for (uint8_t i = 0; i < 4; i++) di[i] = 1;
    bank.addHolding(0, hr, 8);
    bank.addInputs(0, ir, 4);
    bank.addCoils(0, coils, 8);
    bank.addDiscretes(0, di, 4);
    Serial1.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    server.begin();
}

void loop() {
    server.task();
    static uint32_t last = 0;
    if (millis() - last >= 3000) {
        last = millis();
        Serial.print(BOARD_TAG); Serial.print("req="); Serial.print(server.stats().requests);
        Serial.print(" resp="); Serial.print(server.stats().responses);
        Serial.print(" exc="); Serial.print(server.stats().exceptions);
        Serial.print(" frame="); Serial.println(port.stats().framingErrors);
    }
}
