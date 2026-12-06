// Battery: ESP32-WROOM Modbus RTU slave on UART1 (GPIO16/17), console on USB.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

// Every console line carries this tag, so a log says which board spoke.
#define BOARD_TAG "[WROOM] "

#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600
#define UNIT 1

uint16_t hr[16];
uint16_t ir[8];
uint16_t coils[16];
uint16_t di[8];

modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
modbus::RtuPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::Server server(port, bank, UNIT);

// onWrite counters, to check the notification reaches the application once.
volatile uint16_t writeEvents = 0;
volatile uint16_t lastAddr = 0xFFFF;
volatile uint16_t lastCount = 0;

#if MODBUS_ENABLE_ON_WRITE
void onWrite(void*, modbus::Area, uint16_t address, uint16_t count) {
    ++writeEvents;
    lastAddr = address;
    lastCount = count;
}
#endif

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG);
    Serial.println("boot");
    delay(300);
    for (uint16_t i = 0; i < 16; i++) hr[i] = static_cast<uint16_t>(0x1000 + i);
    hr[0] = boardId(MODBUS_BOARD_WROOM);
    for (uint16_t i = 0; i < 8; i++)  ir[i] = static_cast<uint16_t>(0x2000 + i);
    for (uint16_t i = 0; i < 16; i++) coils[i] = 0;
    for (uint16_t i = 0; i < 8; i++)  di[i] = (i & 1) ? 1 : 0;

    bank.addHolding(0, hr, 16);
    bank.addInputs(0, ir, 8);
    bank.addCoils(0, coils, 16);
    bank.addDiscretes(0, di, 8);
#if MODBUS_ENABLE_ON_WRITE
    server.onWrite(&onWrite);
#endif
    Serial1.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    const bool ok = server.begin();
    Serial.println();
    Serial.print("WROOM SLAVE ready="); Serial.print(ok ? 1 : 0);
    Serial.print(" unit="); Serial.print(UNIT);
    Serial.print(" onWrite="); Serial.println(MODBUS_ENABLE_ON_WRITE);
}

void loop() {
    // Control channel: "B<baud>" on the console changes the Modbus speed.
    static char buf[12];
    static uint8_t len = 0;
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            buf[len] = 0;
            if (len > 1 && buf[0] == 'B') {
                Serial.flush();
                const uint32_t baud = strtoul(buf + 1, nullptr, 10);
                Serial1.end();
                port.setBaudrate(baud);
                Serial1.begin(baud, SERIAL_8E1, MB_RX, MB_TX);
                Serial.print("baud now "); Serial.println(baud);
            }
            len = 0;
        } else if (len < sizeof(buf) - 1) {
            buf[len++] = c;
        }
    }
    server.task();
    static uint32_t last = 0;
    if (millis() - last >= 3000) {
        last = millis();
        Serial.print(BOARD_TAG); Serial.print("req="); Serial.print(server.stats().requests);
        Serial.print(" resp="); Serial.print(server.stats().responses);
        Serial.print(" exc="); Serial.print(server.stats().exceptions);
        Serial.print(" wev="); Serial.print(writeEvents);
        Serial.print(" waddr="); Serial.print(lastAddr);
        Serial.print(" wcnt="); Serial.println(lastCount);
    }
}
