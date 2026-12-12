/*
 * SlaveReadWriteCore -- the same slave as SlaveReadWrite, on the main library.
 * Spanish version: examples/es/EsclavoLeerEscribirNucleo/
 *
 * Pair: examples/SlaveReadWrite/ (easy layer, ModbusEasy.h).  The two sketches run the
 * same program; only the declarations and setup() differ.  Read that one first: it
 * explains the idea that the register IS a variable of the program, and it answers the
 * four questions about who changes a value and when the other side finds out.
 *
 * WHICH ONE TO USE
 *   Easy layer (ModbusEasy.h): to start, and for RTU.  Less to declare, and the object
 *     carries the port, the bank and the server for you.
 *   This one (modbus/Modbus.h): when you need TCP, ASCII, a gateway, the receiver
 *     enable pin of a MAX485, several register banks, or any control the wrapper does
 *     not expose.  It is the same engine with fewer layers on top.
 *
 * WHAT CHANGES
 *   The easy layer builds the bank and the server inside ModbusRtuSlave.
 *   Here they are declared explicitly: a port, a bank with its blocks, and a server.
 *   loop() does not change at all -- that is the point of the example.
 *
 * VOCABULARY
 *   slave = server: it holds the registers and answers when asked.
 *   master = client: it asks.  This sketch is the slave.
 *
 * WHERE THE TRAFFIC HAPPENS
 *   Everything that travels on the wire happens inside task().  A slave never sends on
 *   its own; it answers the master that is asking right now.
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
 * WIRING (minimum)
 *   RS-485 module RO -> RX of Serial, DI -> TX of Serial, VCC, GND, A/B to the bus with
 *   the other nodes, 120 ohm at both ends.  On a Nano with the module on D0/D1 the USB
 *   cable must be out while the bus is in use.  A 5 V board must not feed a 3.3 V board
 *   directly; between them go the RS-485 transceivers.
 *
 * USER SETTINGS
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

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

// The three pieces the easy layer hides.
modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::RegisterBank::Block bloques[3];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, MB_UNIT);

// Optional: tells you that the master wrote, without comparing values.
// The write has already been applied when this runs.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t count) {
    if (area == modbus::Area::Holding) {
        registros[REG_ESCRITURAS] = static_cast<uint16_t>(registros[REG_ESCRITURAS] + count);
    }
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);   // the READ line below drives this LED
    pinMode(PIN_RELE, OUTPUT);
    pinMode(PIN_ENTRADA, INPUT_PULLUP);

    // Hand over the arrays, one block per area.
    banco.addHolding(0, registros, REG_COUNT);
    banco.addCoils(0, bobinas, COIL_COUNT);
    banco.addDiscretes(0, entradas, DI_COUNT);
    esclavo.onWrite(alEscribir);          // optional, delete this line to remove it

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);    // the UART is the sketch's job here
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    esclavo.begin();
}

void loop() {
    esclavo.task();                                              // all wire traffic is here

    temperatura = static_cast<uint16_t>(analogRead(A0));         // WRITE: publish a measurement
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: same, no alias

    digitalWrite(LED_BUILTIN, consigna > 500);                   // READ: use what the master wrote
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                   // READ: coil the master wrote
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;     // digital input to discrete input
}
