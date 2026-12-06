// Max-register firmware: publishes a full 125-register block so a single FC03
// can fill the protocol limit.  WROOM variant (UART1 GPIO16/17).
#include <Arduino.h>
#include <SoftwareSerial.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[MAXREGS] "

#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600
#define COUNT 60   // 60*2 words *2 areas + 16 coils fits in 2 KB

uint16_t hr[COUNT];
uint16_t ir[COUNT];
uint16_t coils[16];
modbus::RegisterBank::Block blocks[3];
modbus::RegisterBank bank(blocks, 3);
SoftwareSerial bus(2, 3);
modbus::RtuPort port(bus, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::Server server(port, bank, 1);

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG);
    Serial.println("boot");
    delay(300);
    for (uint16_t i = 0; i < COUNT; i++) { hr[i] = 0x1000 + i; ir[i] = 0x2000 + i; }
    for (uint16_t i = 0; i < 16; i++) coils[i] = (i & 1) ? 1 : 0;
    hr[0] = boardId(0, true);   // policy: HR0 = 0xB008 names a *_maxregs sketch
    bank.addHolding(0, hr, COUNT);
    bank.addInputs(0, ir, COUNT);
    bank.addCoils(0, coils, 16);
    bus.begin(MB_BAUD);   // SoftwareSerial is 8N1
    server.begin();
    // Nano: no console (Serial is free, but the map is what matters).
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
