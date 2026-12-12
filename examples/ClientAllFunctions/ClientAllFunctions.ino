/*
 * ClientAllFunctions -- one RTU master that sends every public function code, once.
 * Spanish version: examples/es/ClienteTodasLasFunciones/
 *
 * Pair: examples/ServerAllFunctions/.  Flash that sketch on another board, wire the two
 * to the same RS-485 pair, and this one walks the whole table against it: one request,
 * its answer, the next request.  docs/FUNCTION_CODES.md explains each function with the
 * bytes of the example printed in the specification.
 *
 * VOCABULARY
 *   master = client: it asks.  slave = server: it answers.  This sketch is the master.
 *
 * HOW IT WORKS
 *   `step` says which request comes next.  loop() sends it when nothing is in flight;
 *   the library calls done() when the answer, an exception or the time-out arrives;
 *   done() notes the result and moves to the next step.  There is no delay() anywhere:
 *   loop() keeps turning while the answer is on its way.
 *
 * WHAT YOU SEE
 *   Where there is a console (ESP32; STM32 with USB CDC), one line per function:
 *       FC03 ok
 *       FC08 exception 1        <- the slave was built without that function
 *   Everywhere, on LED_BUILTIN after the last step: steady = every answer was the one
 *   expected; blinking = at least one request failed.  "Exception 1" (illegal function)
 *   counts as expected for the optional groups, because a slave with 2 KB of RAM is built
 *   without them and says so.
 *
 * USER SETTINGS: MB_UNIT (the slave), MB_BAUD, and on ESP32 the two pins.
 *
 * WIRING (minimum)
 *   RS-485 module RO -> RX, DI -> TX, VCC, GND, A/B to the bus with the slave,
 *   120 ohm at both ends.  A 5 V board must not feed a 3.3 V board directly.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

// USER SETTINGS: edit the following values
#ifndef MB_UNIT
  #define MB_UNIT 1            // the slave to talk to (ServerAllFunctions uses 1)
#endif
#ifndef MB_BAUD
  #define MB_BAUD 9600
#endif
#define MB_TIMEOUT 500         // ms to wait for each answer

// The serial port of the bus.
//   Uno, Nano    Serial (pins 0 and 1); unplug the module to upload
//   ESP8266      Serial
//   ESP32        Serial1 on the two pins below (the USB console keeps working)
//   STM32        Serial1 = PA10/PA9 on a Black Pill
#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) GPIO16/17 are taken: choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif
// The console is only usable where it is not the same port as the bus.
#if defined(ESP32) || (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define MB_CONSOLE Serial
#else
  struct NoConsole {                     // no console: the bus already owns Serial
      void begin(unsigned long) {}
      void print(const char*) {}
      void print(uint8_t) {}
      void println(uint8_t) {}
      void println(const char*) {}
  };
  static NoConsole MB_CONSOLE;
#endif
#ifndef LED_BUILTIN
  #define LED_BUILTIN 2
#endif

modbus::RtuPort port(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client client(port, millis, MB_TIMEOUT);

// Where the answers land.  Small on purpose: this has to fit a board with 2 KB of RAM.
uint16_t words[8];
bool bits[16];
uint8_t bytes[70];             // 70 = the longest FC12 answer: 6 bytes of counters + 64 events
uint16_t length = 0;
uint16_t word1 = 0, word2 = 0;
uint8_t byte1 = 0;
const uint16_t toWrite[2] = {0x000A, 0x0102};
const bool bitsToWrite[4] = {true, false, true, true};

// One row per step: the function code, for the report, and whether exception 1
// ("the slave does not implement it") is an acceptable answer for that function.
struct Step { uint8_t fc; bool optional; };
const Step steps[] = {
    {1, false}, {2, false}, {3, false}, {4, false}, {5, false}, {6, false}, {15, false},
    {16, false}, {22, false}, {23, false}, {7, true}, {17, true}, {24, true},
    {8, true}, {11, true}, {12, true}, {20, true}, {21, true}, {43, true},
};
const uint8_t stepCount = sizeof(steps) / sizeof(steps[0]);
uint8_t step = 0;
bool waiting = false;
uint8_t failures = 0;

// The library calls this once per request, with the outcome.
void done(void*, modbus::Result result, const modbus::Frame&) {
    // An exception is not a result of its own: the library reports ExceptionReceived and
    // keeps the code the slave sent.  Code 1 is "illegal function".
    const bool refused = (result == modbus::Result::ExceptionReceived) &&
                         (client.lastExceptionCode() == modbus::Exception::IllegalFunction);
    const bool good = (result == modbus::Result::Ok) || (refused && steps[step].optional);
    MB_CONSOLE.print("FC");
    MB_CONSOLE.print(steps[step].fc);
    if (result == modbus::Result::Ok) MB_CONSOLE.println(" ok");
    else if (refused) MB_CONSOLE.println(" exception 1");
    else MB_CONSOLE.println(" FAILED");
    if (!good) ++failures;
    ++step;
    waiting = false;
}

// Sends the request of the current step.  True when it was queued.
bool sendStep() {
    switch (steps[step].fc) {
        case 1:  return client.readCoils(MB_UNIT, 0, 16, bits, done);
        case 2:  return client.readDiscreteInputs(MB_UNIT, 0, 16, bits, done);
        case 3:  return client.readHolding(MB_UNIT, 0, 8, words, done);
        case 4:  return client.readInputRegisters(MB_UNIT, 0, 8, words, done);
        case 5:  return client.writeCoil(MB_UNIT, 3, true, done);
        case 6:  return client.writeSingle(MB_UNIT, 1, 0x0003, done);
        case 15: return client.writeCoils(MB_UNIT, 4, bitsToWrite, 4, done);
        case 16: return client.writeHolding(MB_UNIT, 2, toWrite, 2, done);
        case 22: return client.maskWrite(MB_UNIT, 4, 0x00F2, 0x0025, done);
        case 23: return client.readWriteHolding(MB_UNIT, 0, 6, 6, toWrite, 2, words, done);
        case 7:  return client.readExceptionStatus(MB_UNIT, &byte1, done);
        case 17: return client.reportServerId(MB_UNIT, bytes, sizeof(bytes), &length, done);
        case 24: return client.readFifo(MB_UNIT, 200, words, 8, &word1, done);
        case 8:  return client.diagnostics(MB_UNIT, 0x0000, 0xA537, &word1, done);
        case 11: return client.readCommEventCounter(MB_UNIT, &word1, &word2, done);
        case 12: return client.readCommEventLog(MB_UNIT, bytes, sizeof(bytes), &length, done);
        case 20: return client.readFileRecord(MB_UNIT, 1, 0, 2, words, done);
        case 21: return client.writeFileRecord(MB_UNIT, 1, 0, 2, toWrite, done);
        default: return client.readDeviceId(MB_UNIT, 0x01, 0x00, bytes, sizeof(bytes), &length, done);
    }
}

void setup() {
    MB_CONSOLE.begin(115200);
    pinMode(LED_BUILTIN, OUTPUT);
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    port.begin();
}

void loop() {
    client.task();                          // receives answers and calls done()
    if (step < stepCount) {
        if (!waiting) {
            if (sendStep()) waiting = true;
            else { ++failures; ++step; }    // could not even be queued
        }
        return;
    }
    // The walk is over: steady light = all as expected, blinking = something failed.
    digitalWrite(LED_BUILTIN, (failures == 0 || (millis() / 250) % 2) ? HIGH : LOW);
}
