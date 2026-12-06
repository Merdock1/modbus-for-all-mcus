// Battery: STM32F411 Modbus RTU slave, full register map, console on USB CDC.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[F411] "

#define MB_BAUD 9600

uint16_t hr[16];      // holding 0..15
uint16_t ir[8];       // input registers 0..7
uint16_t coils[16];   // coils 0..15
uint16_t di[8];       // discrete inputs 0..7

modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
modbus::RtuPort port(Serial2, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(PA3);
    port.setTxPin(PA2);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG);
    Serial.println("boot");
    delay(1200);
    for (uint16_t i = 0; i < 16; i++) hr[i] = static_cast<uint16_t>(0x1000 + i);
    hr[0] = boardId(MODBUS_BOARD_F411);
    for (uint16_t i = 0; i < 8; i++)  ir[i] = static_cast<uint16_t>(0x2000 + i);
    for (uint16_t i = 0; i < 16; i++) coils[i] = 0;
    for (uint16_t i = 0; i < 8; i++)  di[i] = (i & 1) ? 1 : 0;

    bank.addHolding(0, hr, 16);
    bank.addInputs(0, ir, 8);
    bank.addCoils(0, coils, 16);
    bank.addDiscretes(0, di, 8);

    Serial2.begin(MB_BAUD, SERIAL_8E1);
    const bool ok = server.begin();
    Serial.println();
    Serial.print("F411 SLAVE ready="); Serial.print(ok ? 1 : 0);
    Serial.print(" blocks="); Serial.println(bank.blockCount());
}

void loop() {
    server.task();
    static uint32_t last = 0;
    if (millis() - last >= 3000) {
        last = millis();
        Serial.print(BOARD_TAG); Serial.print("req="); Serial.print(server.stats().requests);
        Serial.print(" resp="); Serial.print(server.stats().responses);
        Serial.print(" exc="); Serial.print(server.stats().exceptions);
        Serial.print(" ign="); Serial.print(server.stats().ignored);
        Serial.print(" crc="); Serial.print(port.stats().crcErrors);
        Serial.print(" frm="); Serial.println(port.stats().framingErrors);
    }
}
