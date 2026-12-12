/*
 * TcpSlaveReadWrite -- the same slave as SlaveReadWrite, reached over WiFi instead of RS-485.
 * Spanish version: examples/es/EsclavoLeerEscribirTcp/
 *
 * Pair: examples/SlaveReadWrite/ (RS-485, easy layer).  The five cases are the same and the
 * idea is the same -- the register IS a variable of the program.  What changes is only how
 * the frames arrive: a TCP socket instead of a serial port.  Read that one first.
 *
 * WHAT IT DOES
 *   Publishes a measurement, uses a setpoint a client writes, mirrors one coil to an output,
 *   turns a digital input into a discrete input, and counts the writes a client makes.
 *
 * THE ONE IDEA
 *       uint16_t registros[4];
 *       uint16_t& temperatura = registros[0];     // another name, same two bytes
 *       banco.addHolding(0, registros, 4);        // hands over the ADDRESS, no copy
 *
 *   There is no call that writes a register or reads one.  Assigning to the variable is
 *   publishing; using the variable is consuming what the client wrote.
 *
 * WHERE THE TRAFFIC HAPPENS
 *   Everything that travels on the wire happens inside task().  A slave never sends on its
 *   own: it answers the client that is asking right now.
 *
 * WHO CHANGES A VALUE, HOW THE OTHER SIDE LEARNS, HOW LONG IT TAKES
 *   | who changes it          | how the other side learns      | how long          |
 *   |-------------------------|--------------------------------|-------------------|
 *   | this slave changes one  | the client reads it on its next| up to one read    |
 *   | of its own variables    | poll                           | period            |
 *   | the client, periodic    | this variable changes by itself| up to one write   |
 *   | write line              | inside task()                  | period            |
 *   | the client, on request  | same, right after the request  | one transaction   |
 *
 * ANSWERS TO THE FOUR QUESTIONS
 *   1. "I do not see where the value is passed to the register."
 *      There is no step.  `temperatura` IS `registros[0]`.  See the two WRITE lines: one
 *      assigns through the alias, the other writes `registros[REG_SEGUNDOS]` with no alias.
 *   2. "How does the library know I changed a value and has to send it?"
 *      As a slave it does not know and does not need to.  It answers with whatever is in
 *      the variable when the client asks.
 *   3. "What if the slave changes a value?"
 *      The client sees it on its next read, at most one polling period later.
 *   4. "What if the client changes a value?"
 *      The variable changes by itself inside task(), and onWrite() tells you the moment.
 *
 * WIRING
 *   Nothing but WiFi.  No transceiver, no twisted pair, no termination.  The price is that
 *   a cable fault is now a network fault: no answer means "keep the last value", not
 *   "the wire is broken".
 *
 * USER SETTINGS
 */
#include <modbus/Modbus.h>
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

#define PIN_RELE 12          // coil 0 drives this output
#define PIN_ENTRADA 4        // digital input 0 becomes discrete input 0

// One name per register.  The first name of each area is address 0.
enum : uint16_t { REG_TEMPERATURA, REG_CONSIGNA, REG_SEGUNDOS, REG_ESCRITURAS, REG_COUNT };
enum : uint16_t { COIL_RELE, COIL_COUNT };
enum : uint16_t { DI_ENTRADA, DI_COUNT };

// The storage.  These arrays belong to the sketch; the library only keeps their address.
uint16_t registros[REG_COUNT];
uint16_t bobinas[COIL_COUNT];
uint16_t entradas[DI_COUNT];

// Another name for the same memory.  No copy, no setter, no getter.
uint16_t& temperatura = registros[REG_TEMPERATURA];
uint16_t& consigna    = registros[REG_CONSIGNA];
// registros[REG_SEGUNDOS] and registros[REG_ESCRITURAS] have no alias on purpose.

modbus::Coil rele(bobinas[COIL_RELE]);       // behaves like a bool, same memory

// Copy this block as it is: it is the only thing a TCP slave needs on top of a serial one.
modbus::TcpServer puerto(TCP_PORT);          // listens on 502
modbus::RegisterBank::Block bloques[3];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // unit 0: TCP has no unit, the socket is it
// -------------------------------------------------------------------------------------

bool arrancado = false;                      // the listener starts when WiFi is up

// Optional: tells you that the client wrote, without comparing values.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t count) {
    if (area == modbus::Area::Holding) {
        registros[REG_ESCRITURAS] = static_cast<uint16_t>(registros[REG_ESCRITURAS] + count);
    }
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);   // the READ line below drives this LED
    pinMode(PIN_RELE, OUTPUT);
    pinMode(PIN_ENTRADA, INPUT_PULLUP);

    banco.addHolding(0, registros, REG_COUNT);
    banco.addCoils(0, bobinas, COIL_COUNT);
    banco.addDiscretes(0, entradas, DI_COUNT);
    esclavo.onWrite(alEscribir);          // optional

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // no wait here: loop() starts serving when ready
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;              // no delay, no busy wait
    if (!arrancado) { esclavo.begin(); arrancado = true; }  // starts listening once

    esclavo.task();                                          // all wire traffic is here

    temperatura = static_cast<uint16_t>(analogRead(A0));      // WRITE: publish a measurement
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: same, no alias

    digitalWrite(LED_BUILTIN, consigna > 500);                // READ: use what the client wrote
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                // READ: coil the client wrote
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;  // digital input to discrete input
}
