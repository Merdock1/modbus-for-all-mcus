/*
 * EasyRtuMaster - poll a slave without blocking, and deliver a command for sure.
 *
 * Pair: examples/EasyRtuSlave/.  The two run against each other as they come.
 *
 * What it does:
 *   Reads HR0..HR2 of unit 1 (analog input, seconds, setpoint) every 200 ms.  When the
 *   slave's analog input goes above 512 it orders the slave's LED on (COIL0), and off when
 *   it goes back below.  The LED of this board is on while something is wrong.
 *
 * A COMMAND IS DONE WHEN THE SLAVE CONFIRMS IT
 *   The order is not taken as delivered when it is sent, only when the slave answers it:
 *   request() sends it, pending() says the answer (or the time-out) has arrived, and ok()
 *   says whether it was accepted.  If not, the master tries again after RETRY_MS, at most
 *   MAX_TRIES times; then it gives up until the wanted value changes.  That is the master
 *   of the specifications: MODBUS over Serial Line V1.02, 2.4.1 ("enabling a retry of the
 *   request.  The maximum number of retries depends on the master set-up") and the TCP
 *   Implementation Guide V1.0b, 4.4.1.4 (wait longer than the response time before a retry).
 *   An exception from the slave (06, Server Device Busy, included: APP section 7, "the client
 *   should retransmit the message later") counts as a failed attempt and is retried after
 *   RETRY_MS like a time-out.  The table only retries by itself when its own port is busy
 *   (the bus is local), which is not an answer of the slave.
 *   Engineering note, not a rule of the standard: do not retry blindly an order that acts
 *   each time it arrives (a pulse, a counter step); this one sets a state, so repeating it
 *   is harmless.
 *
 * Wiring (RS-485): TX -> DI, RX -> RO, A/B -> bus, GND.
 *   DE_PIN = -1 for an automatic-direction module; a GPIO for MAX485 (DE and /RE joined).
 *
 * USER SETTINGS: SLAVE_ID, BAUD, DE_PIN, MAX_TRIES, RETRY_MS and, on an ESP32, the two pins.
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS: edit the following values
#if defined(ESP32)
  #define SERIAL_PORT Serial1
  #ifndef MB_RX
    #define MB_RX 18       // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17       // GPIO17 = U1TXD
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define SERIAL_PORT Serial1   // PA10/PA9 on a Black Pill
#else
  #define SERIAL_PORT Serial
#endif
#ifndef SLAVE_ID
  #define SLAVE_ID 1       // the slave to ask; EasyRtuSlave is unit 1
#endif
#define BAUD 9600
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define DE_PIN -1
#define MAX_TRIES 3        // attempts for one command before giving up
#define RETRY_MS 1000      // wait before a new attempt, longer than the 1000 ms response time-out

// The slave's map (EasyRtuSlave).  Addresses are base 0.
enum : uint16_t { ANALOG_IN, SECONDS, SETPOINT, HR_COUNT };
enum : uint16_t { LED_COIL = 0 };

uint16_t slaveRegs[HR_COUNT] = {0};   // filled by the table
bool ledCommand[1] = {false};         // the value the command line writes to COIL0

ModbusRtuMaster master(SERIAL_PORT, DE_PIN);
int8_t readLine = -1;
int8_t commandLine = -1;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Describe the table: what to read/write and how often.
    readLine = master.readHolding(SLAVE_ID, 0, HR_COUNT, slaveRegs, 200);
    commandLine = master.writeCoils(SLAVE_ID, LED_COIL, 1, ledCommand, 0);   // on request
    // 2) Configure the UART (8E1, serial line specification 2.5.1) and start the table.
#if defined(ESP32)
    const bool started = master.begin(BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    const bool started = master.begin(BAUD, SERIAL_8E1);
#endif
    if (!started || readLine < 0 || commandLine < 0) {
        for (;;) { digitalWrite(LED_BUILTIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Never blocks: completes the pending exchange and starts the next one.
    master.task();

    static bool sending = false;      // a command is on its way
    static bool confirmed = false;    // the value the slave accepted last
    static bool known = false;        // the slave has accepted at least one command
    static uint8_t tries = 0;         // failed attempts for the current value
    static uint32_t nextTry = 0;

    // The confirmation of the last attempt has arrived: answer or time-out.
    if (sending && !master.pending(commandLine)) {
        sending = false;
        if (master.ok(commandLine)) { confirmed = ledCommand[0]; known = true; tries = 0; }
        else { ++tries; nextTry = millis() + RETRY_MS; }
    }

    // What the slave should have, from what was read.  A new value starts its own tries.
    const bool wanted = master.ok(readLine) && slaveRegs[ANALOG_IN] > 512;
    if (wanted != ledCommand[0] && !sending) tries = 0;
    const bool needed = !known || wanted != confirmed;
    if (!sending && needed && tries < MAX_TRIES && static_cast<int32_t>(millis() - nextTry) >= 0) {
        ledCommand[0] = wanted;
        sending = master.request(commandLine);   // goes out as soon as the bus is free
    }

    // This board's LED: on while the slave does not answer or a command could not be delivered.
    digitalWrite(LED_BUILTIN, (!master.ok(readLine) || tries >= MAX_TRIES) ? HIGH : LOW);
}
