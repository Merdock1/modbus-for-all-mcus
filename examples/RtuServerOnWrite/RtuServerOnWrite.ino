/*
 * RtuServerOnWrite - react once when the master writes a register.
 *
 * What it does:
 *   Publishes one register written by the sketch (HR0 = analog input) and one
 *   command register written by the master (HR1 = setpoint), plus an output
 *   coil.  When the master writes HR1 the sketch runs onWrite() once, after the
 *   Modbus response, and applies the output immediately.
 *
 * Wiring (RS-485): TX -> DI, RX -> RO, A/B -> bus, GND.
 *   MB_DE_PIN = -1 for an auto-direction module; a GPIO for MAX485.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT, MB_DE_PIN and OUTPUT_PIN.
 *
 * Cost: on an Uno, onWrite adds 4 B RAM and about 230 B flash versus
 * MODBUS_ENABLE_ON_WRITE=0.  Disable it in build_flags if not needed.
 *
 * Safety: an output that can cause damage must not depend only on what a
 * master writes.  WriteValidator can reject a value before it is stored.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  On boards with PSRAM (ESP32-CAM, WROVER) GPIO16/17 are taken: choose free pins
  #endif
  #ifndef MB_TX
    #define MB_TX 17
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif

// USER SETTINGS: edit the following values
#define MB_BAUD 9600
#ifndef MB_UNIT
  #define MB_UNIT 1   // overridable from the build (-DMB_UNIT=7), so one bus can hold several
#endif
// -1 = no DE pin (auto-direction module).  n = GPIO wired to DE and /RE.
#define MB_DE_PIN -1
#define OUTPUT_PIN LED_BUILTIN

// One name per register; the first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SETPOINT, HR_COUNT };   // sketch, master
enum : uint16_t { COIL_OUTPUT, COIL_COUNT };

uint16_t holdingValues[HR_COUNT];
uint16_t coilValues[COIL_COUNT];

// Named variables: each one IS the register (same memory, no copy).
uint16_t& analogIn = holdingValues[HR_ANALOG_IN];   // written by the sketch
uint16_t& setpoint = holdingValues[HR_SETPOINT];    // written by the master
modbus::Coil output(coilValues[COIL_OUTPUT]);       // output state

modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

// Runs once per accepted master write, after the Modbus response was sent.
// A multiple write notifies once with the whole range, so test the range.
// It may read or modify the bank; keep it short because it blocks task().
void onMasterWrite(void* context, modbus::Area area, uint16_t address,
                   uint16_t count) {
    (void)context;
    if (area == modbus::Area::Holding &&
        address <= HR_SETPOINT && address + count > HR_SETPOINT) {
        // The new setpoint is already stored here.
        // Example: EEPROM.put(0, setpoint);   // one write, not a poll
        output = setpoint > 0;
        digitalWrite(OUTPUT_PIN, output ? HIGH : LOW);
    }
    if (area == modbus::Area::Coil &&
        address <= COIL_OUTPUT && address + count > COIL_OUTPUT) {
        digitalWrite(OUTPUT_PIN, output ? HIGH : LOW);
    }
}

void setup() {
    pinMode(OUTPUT_PIN, OUTPUT);
    // 1) Configure the UART in the Modbus RTU format and start answering.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    const bool started = server.begin();
#else
    const bool started = server.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Publish the sketch arrays and install the notification.
    bank.addHolding(0, holdingValues, HR_COUNT);
    bank.addCoils(0, coilValues, COIL_COUNT);
    server.onWrite(&onMasterWrite);
    // 3) A rejected begin() leaves the server mute: show it.
    if (!started) {
        for (;;) { digitalWrite(OUTPUT_PIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Serve the bus on every pass; the output is applied by onWrite(), not here.
    server.task();

    // Sketch -> master: publish the sensor.
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        analogIn = static_cast<uint16_t>(analogRead(A0));
    }
}
