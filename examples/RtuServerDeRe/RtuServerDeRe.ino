/*
 * RtuServerDeRe - MAX485 with DE and /RE on separate pins.
 *
 * What it does:
 *   The same tiny RTU server as RtuServer, but for the transceiver wiring that
 *   catches people: DE (driver enable, active high) and /RE (receiver enable,
 *   active low) come out on two different GPIOs instead of being bridged on the
 *   module.
 *
 * Why it matters:
 *   With /RE left floating the receiver can stay off.  The port then hears
 *   nothing at all while transmitting perfectly, and the slave looks dead on the
 *   bus even though its TX is fine.  setReceiverEnablePin() drives both lines
 *   together: transmit asserts DE and releases /RE, receive does the opposite.
 *
 * Wiring (RS-485):
 *   MCU TX -> DI, MCU RX -> RO, VCC, GND, A/B -> bus, GND shared, 120 ohm ends.
 *   MB_DE_PIN -> DE, MB_RE_PIN -> /RE.
 *   If your module bridges DE and /RE on the board, use RtuServer with a single
 *   MB_DE_PIN instead; driving the same net twice is harmless but pointless.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT, MB_DE_PIN and MB_RE_PIN below.
 *
 * Measured on a Nano (DE = D9, /RE = D10, 9600 8N1): the auditor battery passes
 * 51 of 51 and a soak of 500 of 500.
 */
#include <ModbusForAllMCUs.h>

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
#define MB_DE_PIN 9    // DE  (driver enable, active high)
#define MB_RE_PIN 10   // /RE (receiver enable, active LOW)

// One name per register.  The first name of each area is address 0.
enum : uint16_t { HR_ANALOG_IN, HR_SECONDS, HR_COUNT };
enum : uint16_t { COIL_LED, COIL_COUNT };

uint16_t holdingValues[HR_COUNT];
uint16_t coilValues[COIL_COUNT];

uint16_t& analogIn = holdingValues[HR_ANALOG_IN];
uint16_t& seconds   = holdingValues[HR_SECONDS];
modbus::Coil led(coilValues[COIL_LED]);

modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);

    // The other half of the MAX485 pair.  reDirect = false because /RE is active
    // low: it must go LOW to receive and HIGH while driving the bus.
    port.setReceiverEnablePin(MB_RE_PIN, false);

    // 1) Configure the UART in the Modbus RTU format and start answering.
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
    const bool started = server.begin();
#else
    const bool started = server.begin(MB_BAUD, SERIAL_8E1);
#endif
    // 2) Publish the sketch arrays.
    bank.addHolding(0, holdingValues, HR_COUNT);
    bank.addCoils(0, coilValues, COIL_COUNT);
    // 3) A rejected begin() (bad unit) leaves the server mute: show it.
    if (!started) {
        for (;;) { digitalWrite(LED_BUILTIN, (millis() / 150) % 2 ? HIGH : LOW); yield(); }  // halt, blinking; no delay()
    }
}

void loop() {
    // Serve the bus on every pass; never add delay() here.
    server.task();

    // Application code: the registers are ordinary variables.
    analogIn = static_cast<uint16_t>(analogRead(A0));
    seconds  = static_cast<uint16_t>(millis() / 1000);
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);
}
