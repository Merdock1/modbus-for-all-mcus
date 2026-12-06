// Max-register firmware: publishes a full 125-register block so a single FC03
// can fill the protocol limit.  S3 variant (UART1 GPIO16/17), console on COM.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[MAXREGS] "

#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600
#define COUNT 125

uint16_t hr[COUNT];
uint16_t ir[COUNT];
uint16_t coils[2000];
modbus::RegisterBank::Block blocks[3];
modbus::RegisterBank bank(blocks, 3);
modbus::RtuPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG);
    Serial.println("boot");
    delay(300);
    for (uint16_t i = 0; i < COUNT; i++) { hr[i] = 0x1000 + i; ir[i] = 0x2000 + i; }
    for (uint16_t i = 0; i < 2000; i++) coils[i] = (i & 1) ? 1 : 0;
    hr[0] = boardId(0, true);   // policy: HR0 = 0xB008 names a *_maxregs sketch
    bank.addHolding(0, hr, COUNT);
    bank.addInputs(0, ir, COUNT);
    bank.addCoils(0, coils, 2000);
    Serial1.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    server.begin();
    Serial.print("MAXREGS slave ready, holding="); Serial.print(COUNT);
    Serial.print(" coils=2000 baud="); Serial.println(MB_BAUD);
}

void loop() {
    server.task();
    static uint32_t last = 0;
    if (millis() - last >= 5000) {
        last = millis();
        Serial.print(BOARD_TAG); Serial.print("req="); Serial.print(server.stats().requests);
        Serial.print(" resp="); Serial.print(server.stats().responses);
        Serial.print(" exc="); Serial.print(server.stats().exceptions);
        Serial.print(" crc="); Serial.print(port.stats().crcErrors);
        Serial.print(" frm="); Serial.println(port.stats().framingErrors);
    }
}
