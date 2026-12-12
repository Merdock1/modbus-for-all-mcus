/*
 * MasterReadWriteCore -- the same master as MasterReadWrite, on the main library.
 * Spanish version: examples/es/MaestroLeerEscribirNucleo/
 *
 * Pair: examples/MasterReadWrite/ (easy layer, ModbusEasy.h).  The two sketches run the
 * same program; only the declarations and setup() differ.  Read that one first: it
 * explains that the lines are declared once in setup(), and it answers the four questions
 * about who changes a value and when this side finds out.
 *
 * WHICH ONE TO USE
 *   Easy layer (ModbusEasy.h): to start, and for RTU.  Less to declare.
 *   This one (modbus/Modbus.h): when you need TCP, ASCII, a gateway, the receiver enable
 *     pin, several banks, or any control the wrapper does not expose.
 *
 * WHAT CHANGES
 *   The easy layer builds the port, the client and the table inside ModbusRtuMaster.
 *   Here they are declared explicitly, and the table is still what loop() drives -- which
 *   is why loop() does not change at all.
 *
 * VOCABULARY
 *   master = client: it asks.  slave = server: it answers.  This sketch is the master.
 *
 * THE LINES ARE DECLARED ONCE, IN setup()
 *   readHolding() and writeHolding() do not send anything.  They add a line to a table
 *   and hand it the address of the variable that holds the value:
 *
 *       lineaLeer = readHolding(2, 0, 2, leidosA, 500);      // every 500 ms
 *       lineaPedir = writeHolding(4, 1, 1, &consigna, 0);    // 0: only when asked
 *
 *   task() does the work.  In loop() the only thing left is to use variables.
 *
 * WHERE THE TRAFFIC HAPPENS
 *   Everything happens inside task().  One exchange is in flight at a time, and a request()
 *   during an exchange is queued for the next turn of that line, not sent on top of it.
 *
 * WHO CHANGES A VALUE, HOW THE OTHER SIDE LEARNS, HOW LONG IT TAKES
 *   | who changes it          | how this side learns           | how long          |
 *   |-------------------------|--------------------------------|-------------------|
 *   | the slave, on its own   | the next read of that line     | up to its period  |
 *   | this master, a write    | the slave answers the write;   | one transaction   |
 *   | line                    | the next read shows it         |                   |
 *   | a SCADA, through TCP    | same as the first row          | up to its period  |
 *
 * ANSWERS TO THE FOUR QUESTIONS
 *   1. "I do not see where the value is passed to the register."
 *      There is no step.  The array is handed to the table once and task() writes every
 *      answer straight into it.  `leidosA[0]` is a register of unit 2.
 *   2. "How does the library know I changed a value and has to send it?"
 *      It does not watch anything.  With a period the table keeps asking by itself; with
 *      0 you call request() for one exchange.  Without task() nothing ever leaves.
 *   3. "What if the slave changes a value?"
 *      You see it on the next read of that line, so after at most one period.  Modbus has
 *      no notification.
 *   4. "What if the master changes a value?"
 *      writeHolding() registers a write line.  Do not trust it until ok() says the slave
 *      accepted it; until then the slave still holds the old value.
 *
 * WIRING (minimum)
 *   RS-485 module RO -> RX, DI -> TX, VCC, GND, A/B to the bus with the other nodes,
 *   120 ohm at both ends.  A 5 V board must not feed a 3.3 V board directly.
 *
 * USER SETTINGS
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

#define MB_BAUD 9600
#define MB_TIMEOUT 1000    // milliseconds before an unanswered question is given up
#define MB_PERIODO 500     // milliseconds between reads, and between heartbeats
#define PIN_BOTON 7        // to ground; each press changes the setpoint
#ifndef MB_ESCLAVO_A
  #define MB_ESCLAVO_A 2   // overridable from the build, for a bench with other units
#endif
#ifndef MB_ESCLAVO_B
  #define MB_ESCLAVO_B 4
#endif

// The port the RS-485 module is wired to.  "Serial" is only the bus where the console
// and the bus are not the same peripheral, which is not true on every board:
//   Uno / Nano   Serial  = D0/D1      (the USB cable must be out while the bus is in use)
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 = a free UART (the USB console keeps working)
//   STM32        Serial1 = PA10/PA9 on a Black Pill (also "Serial" unless USB CDC is on)
#if defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#elif defined(ESP32)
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
// The console is only usable where it is not the same port as the bus.  On Uno, Nano and
// ESP8266 the bus IS Serial, so printing would put text on the RS-485 pair and break the
// frames; on those boards the result is shown on LED_BUILTIN instead (on some boards
// that LED is active low, so there it is lit when the read FAILS; still a sign of
// life).  On ESP32 the bus is Serial1 and the console keeps working; on STM32 it does
// only when the board's USB CDC is enabled, because otherwise Serial IS Serial1.
#if defined(ESP32) || (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define MB_CONSOLE Serial
#else
  struct NoConsole {                     // no console: the bus already owns Serial
      void begin(unsigned long) {}
      void print(const char*) {}
      void print(uint16_t) {}
      void println(uint16_t) {}
      void println(const char*) {}
  };
  static NoConsole MB_CONSOLE;
#endif


modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client cliente(puerto, millis, MB_TIMEOUT);
modbus::PollTable maestro(cliente, millis);   // the table loop() drives

// One array per slave.  These are where the answers land, not a copy of a copy.
uint16_t leidosA[2];
uint16_t leidosB[2];
uint16_t consigna = 0;                        // the value the write line sends
uint16_t latido = 0;                          // the heartbeat the write line sends
int8_t lineaLeer = -1;
int8_t lineaLeerB = -1;
int8_t lineaPedir = -1;                       // write, only when request() asks
int8_t lineaLatido = -1;                      // write, every period
uint16_t antesA = 0;
uint16_t antesB = 0;
bool antesPulsado = false;
bool antesEnFallo = false;

void setup() {
    MB_CONSOLE.begin(115200);
    pinMode(LED_BUILTIN, OUTPUT);   // the result, on boards without a console
    pinMode(PIN_BOTON, INPUT_PULLUP);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    puerto.begin();

    // Register the lines.  No frame is sent here: only the table is filled in.
    lineaLeer   = maestro.readHolding(MB_ESCLAVO_A, 0, 2, leidosA, MB_PERIODO);
    lineaLeerB  = maestro.readHolding(MB_ESCLAVO_B, 0, 2, leidosB, MB_PERIODO);
    lineaPedir  = maestro.writeHolding(MB_ESCLAVO_B, 1, 1, &consigna, 0);
    lineaLatido = maestro.writeHolding(MB_ESCLAVO_A, 3, 1, &latido, MB_PERIODO);
}

void loop() {
    maestro.task();                                        // the only place the bus is used

    const bool pulsado = digitalRead(PIN_BOTON) == LOW;     // a press changes the setpoint
    if (pulsado && !antesPulsado) {
        consigna = static_cast<uint16_t>(consigna + 10);
        maestro.request(lineaPedir);                       // WRITE: only now, and only once
    }
    antesPulsado = pulsado;

    latido = static_cast<uint16_t>(millis() / 1000);       // WRITE: sent every MB_PERIODO

    digitalWrite(LED_BUILTIN, maestro.ok(lineaLeer));      // the result, where there is no console

    if (maestro.ok(lineaLeer) && leidosA[0] != antesA) {    // READ: print it when it changes
        antesA = leidosA[0];
        MB_CONSOLE.print("A ");
        MB_CONSOLE.println(antesA);
    }
    if (maestro.ok(lineaLeerB) && leidosB[1] != antesB) {   // READ: the register that moves
        antesB = leidosB[1];
        MB_CONSOLE.print("B ");
        MB_CONSOLE.println(antesB);
    }
    const bool enFallo = maestro.fails(lineaLeerB) > 2;     // print once when the state changes
    if (enFallo != antesEnFallo) {
        antesEnFallo = enFallo;
        MB_CONSOLE.println(enFallo ? "unit B not answering" : "unit B back");
    }
}
