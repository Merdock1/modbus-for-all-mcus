/*
 * SlaveReadWrite -- an RTU slave whose registers are ordinary variables.
 * Spanish version: examples/es/EsclavoLeerEscribir/
 *
 * WHAT IT DOES
 *   Publishes a measurement for the master to read, uses a setpoint the master
 *   writes, mirrors one coil to an output and one digital input to a discrete
 *   input, and counts the writes the master makes.  Nothing else.
 *
 * VOCABULARY
 *   slave = server: it holds the registers and answers when asked.
 *   master = client: it asks.  This sketch is the slave.
 *
 * THE ONE IDEA
 *   There is no "write to register" call and no "read from register" call.
 *   The register IS a variable of this program.  `registros[0]` and
 *   `temperatura` are two names for the same two bytes of RAM:
 *
 *       uint16_t registros[3];                    // the storage
 *       uint16_t& temperatura = registros[0];     // another name for registros[0]
 *       esclavo.holding(0, registros, 3);         // hands the library the ADDRESS
 *
 *   `holding()` does not copy anything: the library keeps the pointer and, when
 *   the master asks, it reads whatever is in those bytes at that moment.  So
 *   assigning to the variable is publishing, and using the variable is
 *   consuming what the master wrote.  Nothing in between.
 *
 * WHERE THE TRAFFIC HAPPENS
 *   Everything that travels on the wire happens inside task().  Nothing else in
 *   this sketch touches the port, and a slave NEVER sends on its own: it only
 *   answers the master that is asking right now.
 *
 * WHO CHANGES A VALUE, HOW THE OTHER SIDE LEARNS, HOW LONG IT TAKES
 *   | who changes it          | how the other side learns      | how long          |
 *   |-------------------------|--------------------------------|-------------------|
 *   | this slave changes one  | the master reads it on its next| up to one read    |
 *   | of its own variables    | poll                           | period            |
 *   | the master, periodic    | this variable changes by itself| up to one write   |
 *   | write line              | inside task()                  | period            |
 *   | the master, on request  | same, right after request()    | one transaction   |
 *   | a SCADA writes here     | this variable changes by itself| one transaction   |
 *   | (same as the previous)  | and onWrite() tells you        |                   |
 *
 * ANSWERS TO THE FOUR QUESTIONS
 *   1. "I do not see where the variable is passed to the register."
 *      There is no step.  `temperatura` IS `registros[0]`.  Look at the two
 *      lines marked WRITE below: the first one assigns through the alias, the
 *      second one writes `registros[2]` with no alias at all, because that
 *      register deliberately has none.  Both are the same kind of statement.
 *   2. "How does the library know I changed a value and has to send it?"
 *      As a slave it does not know and does not need to.  A slave never sends
 *      anything by itself.  When the master asks, task() answers with whatever
 *      value is in the variable at that instant.
 *   3. "What if the slave changes a value?"
 *      The master finds out on its next read, with a delay of at most one
 *      polling period.  This sketch is the slave, so that is the other side's
 *      job; MasterReadWrite shows it.
 *   4. "What if the master changes a value?"
 *      The variable changes by itself inside task().  You read it like any other
 *      variable, and onWrite() tells you the moment it happens, without
 *      comparing anything.
 *
 * WIRING (minimum)
 *   RS-485 module RO -> RX of Serial, DI -> TX of Serial, VCC, GND, A/B to the
 *   bus with the other nodes, 120 ohm at both ends.
 *   On a Nano with the module on D0/D1 the USB cable must be out while the bus is
 *   in use: D0 is shared between the module and the USB bridge.
 *   A 5 V board must not feed a 3.3 V board directly; between them go the RS-485
 *   transceivers, not wires.
 *
 * USER SETTINGS
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// The port the RS-485 module is wired to.  "Serial" is only the bus where the console and
// the bus are not the same peripheral, which is not true on every board:
//   Uno / Nano   Serial  = D0/D1      (the USB cable must be out while the bus is in use)
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 = a free UART (the USB console keeps working)
//   STM32        Serial1 = PA10/PA9 on a Black Pill (also "Serial" unless USB CDC is on)
#if defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#elif defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD; an ESP32 needs the pins in begin()
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#else
  #define MB_SERIAL Serial
#endif


#ifndef MB_UNIT
  #define MB_UNIT 1        // overridable from the build, so one bus can hold several
#endif
// this slave's address on the bus
#define MB_BAUD 9600
#define PIN_RELE 12        // coil 0 drives this output
#define PIN_ENTRADA 4      // digital input 0 becomes discrete input 0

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
// registros[REG_SEGUNDOS] and registros[REG_ESCRITURAS] have no alias on purpose:
// writing them directly is exactly the same kind of statement.

modbus::Coil rele(bobinas[COIL_RELE]);       // behaves like a bool, same memory

ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT);

// Optional: tells you that the master wrote, without comparing values.
// The write has already been applied when this runs.
void onMasterWrite(void*, modbus::Area area, uint16_t, uint16_t count) {
    if (area == modbus::Area::Holding) {
        registros[REG_ESCRITURAS] = static_cast<uint16_t>(registros[REG_ESCRITURAS] + count);
    }
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);   // the READ line below drives this LED
    pinMode(PIN_RELE, OUTPUT);
    pinMode(PIN_ENTRADA, INPUT_PULLUP);

    // Hand over the arrays.  This is the only link between them and Modbus:
    // the library keeps these pointers, it does not copy the values.
    esclavo.holding(0, registros, REG_COUNT);
    esclavo.coils(0, bobinas, COIL_COUNT);
    esclavo.discretes(0, entradas, DI_COUNT);
    esclavo.onWrite(onMasterWrite);          // optional, delete these two lines to remove it

#if defined(ESP32)
    esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    esclavo.begin(MB_BAUD, SERIAL_8E1);
#endif
}

void loop() {
    esclavo.task();                                              // all wire traffic is here

    temperatura = static_cast<uint16_t>(analogRead(A0));         // WRITE: publish a measurement
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: same, no alias

    digitalWrite(LED_BUILTIN, consigna > 500);                   // READ: use what the master wrote
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                   // READ: coil the master wrote
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;     // digital input to discrete input
}
