/*
 * RtuToTcpBridge -- reads two RTU slaves and publishes them to a SCADA over TCP.
 * Spanish version: examples/es/PuenteRtuATcp/
 *
 * WHAT IT DOES
 *   Asks unit 2 and unit 4 for two registers every 500 ms on the RS-485 bus, publishes the
 *   same array over WiFi on port 502, and adds one "communication OK" register per slave so
 *   the SCADA can tell a zero from a silence.
 *
 * ONE ARRAY, TWO JOBS
 *   This is the whole point of the example: the array is where the master writes what it
 *   reads AND the map the TCP side publishes.  There is no copying step between them.
 *
 *       maestro.readHolding(2, 0, 2, &mapa[REG_A0], 500);   // RTU writes here
 *       banco.addHolding(0, mapa, REG_COUNT);               // TCP publishes this
 *
 *   Change a value in `mapa` and the next TCP read already shows it.
 *
 * THE "COMMUNICATION OK" REGISTERS
 *   A register that stops being refreshed looks exactly like a register whose value stopped
 *   changing.  So each slave gets one register that is 1 while its line answers and 0 while
 *   it does not, computed from ok() -- and fails() gives the count of misses in a row.
 *
 * WHERE THE TRAFFIC HAPPENS
 *   Two tasks: maestro.task() moves the RTU side and esclavoTcp.task() moves the TCP side.
 *   Both are non-blocking and both run on every pass of loop().
 *
 * ANSWERS TO THE FOUR QUESTIONS
 *   1. "I do not see where the value is passed to the register."
 *      There is no step.  The master writes into `mapa` and the bank publishes `mapa`; it is
 *      the same memory on both ends.
 *   2. "How does the library know I changed a value and has to send it?"
 *      It does not.  The RTU side asks on its period, and the TCP side answers with whatever
 *      is in `mapa` when the SCADA asks.  Without task() nothing leaves either side.
 *   3. "What if the slave changes a value?"
 *      The next RTU read puts it in `mapa`, and the next TCP read shows it.  At most one
 *      RTU period of delay.
 *   4. "What if the SCADA changes a value?"
 *      It would change `mapa` inside esclavoTcp.task() -- but here the map is owned by the
 *      RTU side, so writes from the SCADA would be overwritten on the next read.  Mark the
 *      block read-only if the SCADA must not write it.
 *
 * WIRING
 *   RS-485 module on the bus, plus WiFi.  A 5 V board must not feed a 3.3 V board directly.
 *
 * USER SETTINGS
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// Put your own network here.  Placeholders on purpose: never commit real credentials.
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502

#define MB_BAUD 9600
#define MB_PERIODO 500     // milliseconds between reads of the same line
#define MB_TIMEOUT 1000    // milliseconds before an unanswered question is given up
#define MB_ESCLAVO_A 2
#define MB_ESCLAVO_B 4

// The port the RS-485 module is wired to.
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 = a free UART (the USB console keeps working)
//   STM32        Serial1 = PA10/PA9
// This example needs WiFi, so it runs on ESP8266 and ESP32 only.
#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#else
  #define MB_SERIAL Serial
#endif

// One name per register.  The first two of each slave are its data; the last two are health.
enum : uint16_t { REG_A0, REG_A1, REG_B0, REG_B1, REG_OK_A, REG_OK_B, REG_COUNT };

// The single array: destination of the reads and the published map at the same time.
uint16_t mapa[REG_COUNT];

// The three pieces the easy layer hides on the RTU side.
modbus::RtuPort puertoRtu(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client cliente(puertoRtu, millis, MB_TIMEOUT);
modbus::PollTable maestro(cliente, millis);

// The TCP side: a server publishing the same array.
modbus::TcpServer puertoTcp(TCP_PORT);
modbus::RegisterBank::Block bloques[1];
modbus::RegisterBank banco(bloques);
modbus::Server esclavoTcp(puertoTcp, banco, 0);

int8_t lineaA = -1;
int8_t lineaB = -1;
bool arrancado = false;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    puertoRtu.begin();

    // Register the questions on the RTU side.  No frame is sent here.
    lineaA = maestro.readHolding(MB_ESCLAVO_A, 0, 2, &mapa[REG_A0], MB_PERIODO);
    lineaB = maestro.readHolding(MB_ESCLAVO_B, 0, 2, &mapa[REG_B0], MB_PERIODO);

    banco.addHolding(0, mapa, REG_COUNT);   // the same array, now published by TCP
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no wait here: loop() starts serving when ready
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;              // no delay, no busy wait
    if (!arrancado) { esclavoTcp.begin(); arrancado = true; }

    maestro.task();                                          // RTU side: reads the slaves
    esclavoTcp.task();                                       // TCP side: answers the SCADA

    mapa[REG_OK_A] = maestro.ok(lineaA) ? 1 : 0;             // WRITE: health of slave A
    mapa[REG_OK_B] = maestro.ok(lineaB) ? 1 : 0;             // WRITE: health of slave B

    digitalWrite(LED_BUILTIN, mapa[REG_OK_A] && mapa[REG_OK_B]);  // both answering
}
