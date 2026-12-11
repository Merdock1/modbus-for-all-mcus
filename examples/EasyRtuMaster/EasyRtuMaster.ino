/*
 * EasyRtuMaster - poll a slave without blocking.
 *
 * What it does:
 *   Reads nine holding registers from slave 2 every 200 ms and writes one
 *   command register on demand.  The LED lights when the slave stops answering.
 *
 * Wiring (RS-485): TX -> DI, RX -> RO, A/B -> bus, GND.
 *   DE_PIN = -1 for an automatic-direction module; a GPIO for MAX485.
 *
 * USER SETTINGS: SERIAL_PORT, SLAVE_ID, BAUD, DE_PIN.
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS: edit the following values
#if defined(ESP32)
  #define SERIAL_PORT Serial2
  #define RX_PIN 25
  #define TX_PIN 26
#else
  #define SERIAL_PORT Serial
#endif
#define SLAVE_ID 2
#define BAUD 9600
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define DE_PIN -1

// Names for the values this sketch reads.  Addresses are base 0.
enum : uint16_t { SENSOR_A, SENSOR_B, COUNTER, SLAVE_STATE };
enum : uint16_t { COMMAND = 6 };

uint16_t sensors[9] = {0};      // filled by the table
uint16_t command = 0;           // written to the slave

ModbusRtuMaster master(SERIAL_PORT, DE_PIN);
int8_t sensorsLine, commandLine;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    // 1) Describe the table: what to read/write and how often.
    sensorsLine = master.readHolding(SLAVE_ID, 0, 9, sensors, 200);
    commandLine = master.writeHolding(SLAVE_ID, COMMAND, 1, &command, 0);  // on request
    // 2) Configure the UART and start the scheduler.
#if defined(ESP32)
    SERIAL_PORT.begin(BAUD, SERIAL_8E1, RX_PIN, TX_PIN);
    master.begin();
#else
    master.begin(BAUD, SERIAL_8E1);
#endif
}

void loop() {
    // Never blocks: completes the pending exchange and starts the next one.
    master.task();

    // Sketch -> slave: send a command when something changes.
    static uint16_t lastCommand = 0;
    const uint16_t wanted = static_cast<uint16_t>(sensors[SENSOR_A] > 512);
    if (wanted != lastCommand) {
        lastCommand = wanted;
        command = wanted;
        master.request(commandLine);      // one write, as soon as the bus is free
    }

    // Data quality: the LED is on while the slave is not answering.
    digitalWrite(LED_BUILTIN, master.ok(sensorsLine) ? LOW : HIGH);
}
