// Bench firmware: ESP32-S3 as a PURE Modbus RTU MASTER, no TCP at all.
//
// This isolates the S3-to-F411 link from the WiFi stack: if the loss disappears
// here, the culprit was the gateway doing TCP and RTU in the same loop.
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include "board_id.h"

#define BOARD_TAG "[S3-RTU] "
#define MB_RX 16
#define MB_TX 17
#define MB_BAUD 9600
#define SLAVE 1

modbus::RtuPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);

modbus::Client client(port, millis, 500);
uint16_t values[2];
volatile bool done = false;
volatile int lastResult = 0;
uint32_t sent = 0, ok = 0, bad = 0;

void onDone(void*, modbus::Result result, const modbus::Frame&) {
    lastResult = static_cast<int>(result);
    done = true;
}

void setup() {
    port.setRxPin(MB_RX);
    port.setTxPin(MB_TX);   // TX idle HIGH, never floating;   // idle level for a wired TTL line
    Serial.begin(115200);
    Serial.print(BOARD_TAG); Serial.print("boot, board id 0x");
    Serial.println(boardId(MODBUS_BOARD_S3), HEX);
    // TTL directo: el pin RX queda sin definir cuando el otro extremo no
    // transmite.  Un pull-up mantiene el nivel de reposo (UART = alto) y evita
    // que un 0 espurio adelante el inicio de trama.
    pinMode(MB_RX, INPUT_PULLUP);
    Serial1.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    client.begin();
    Serial.println("RTU master ready, no TCP");
}

// Raw dump: show exactly what the port reads, byte count included.
static void dumpRaw() {
    static uint32_t seenBytes = 0;
    const uint32_t now = port.stats().rxBytes;
    if (now != seenBytes) {
        seenBytes = now;
    }
}

void loop() {
    client.task();
    static uint32_t lastCrc = 0, lastFrame = 0, lastBytes = 0;
    const uint32_t b = port.stats().rxBytes;
    if ((port.stats().crcErrors != lastCrc || port.stats().framingErrors != lastFrame) &&
        port.stats().rxFrames >= 3) {
        Serial.print(BOARD_TAG); Serial.print("BAD at rxB="); Serial.print(b);
        Serial.print(" rxF="); Serial.print(port.stats().rxFrames);
        Serial.print(" crc="); Serial.print(port.stats().crcErrors);
        Serial.print(" frm="); Serial.print(port.stats().framingErrors);
        Serial.print("  (expected "); Serial.print((port.stats().rxFrames + port.stats().crcErrors) * 9U);
        Serial.print(" B for "); Serial.print(port.stats().rxFrames + port.stats().crcErrors);
        Serial.println(" frames of 9 B)");
        lastCrc = port.stats().crcErrors; lastFrame = port.stats().framingErrors;
    }
    static uint32_t last = 0;
    if (done) {
        done = false;
        if (lastResult == 0) ++ok; else ++bad;
    }
    if (millis() - last >= 50) {          // one request every 50 ms
        last = millis();
        if (client.readHolding(SLAVE, 0, 2, values, &onDone)) ++sent;
    }
    // EXPERIMENT: no periodic console output, to remove the print's blocked time.
    static uint32_t beat = 0;
    if (millis() - beat >= 10000) {
        beat = millis();
        Serial.print(BOARD_TAG);
        Serial.print("sent="); Serial.print(sent);
        Serial.print(" ok="); Serial.print(ok);
        Serial.print(" bad="); Serial.print(bad);
        Serial.print(" crc="); Serial.println(port.stats().crcErrors);
    }
}
