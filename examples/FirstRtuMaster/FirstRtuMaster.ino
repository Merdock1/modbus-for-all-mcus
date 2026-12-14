/*
 * FirstRtuMaster -- the smallest useful RTU master: reads and writes registers and coils.
 * Spanish version: examples/es/PrimerMaestroRtu/
 *
 * This is the master of docs/GETTING_STARTED.md, part A.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstRtuSlave/, on the other board of the same RS-485 pair.
 *
 * WHAT IT DOES, ONCE A SECOND
 *   reads   holding registers 0..3 of the slave
 *   reads   coils 0..3 of the slave
 *   writes  holding registers 2..3: its own seconds and the number 1234
 *   writes  coils 0..3: coil 0 changes every second, so the slave's LED blinks
 * On an ESP32 it prints what it read on the USB console (115200 baud).  On a board whose
 * only serial port is the bus (Uno, Nano, ESP8266) there is no console: the on-board LED
 * is on while the slave answers.
 *
 * USER SETTINGS: MB_UNIT, MB_BAUD and, on an ESP32, the two pins.
 */
#include <ModbusEasy.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // the slave to talk to; FirstRtuSlave uses 1
#endif
#define MB_BAUD 9600         // the same on every device of the bus
#define MB_DE_PIN -1         // -1: a module that turns its driver on by itself;
                             // a MAX485: the pin wired to DE and RE together
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
#define MB_PERIODO 1000      // milliseconds between two rounds of questions

#if defined(ESP32)
  #define MB_SERIAL Serial1  // the USB console stays free
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 receives (to RO of the RS-485 module)
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 transmits (to DI of the RS-485 module)
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1  // PA10 receives, PA9 transmits (Black Pill)
#elif defined(ARDUINO_AVR_MEGA2560)
  #define MB_SERIAL Serial1  // pin 19 receives, pin 18 transmits; the USB stays free
#elif defined(ARDUINO_ARCH_MBED) && (defined(ARDUINO_ARCH_MBED_RP2040) || defined(TARGET_RP2040))
  #error "RP2040 with the Mbed core: RTU does not work there. Install the Earle Philhower core (docs/PLATFORMS.md)"
#elif defined(ARDUINO_ARCH_RP2040)
  #define MB_SERIAL Serial1  // GP1 receives, GP0 transmits (Earle Philhower core); USB free
#else
  #define MB_SERIAL Serial   // Uno, Nano, ESP8266: pin 0 receives, pin 1 transmits
#endif
// ------------------------------------------------------------------------------------

// A console exists only where Serial is not the bus.
#if defined(ESP32) || defined(ARDUINO_AVR_MEGA2560) || defined(ARDUINO_ARCH_RP2040) || \
    (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define HAY_CONSOLA 1
#else
  #define HAY_CONSOLA 0
#endif
#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // some cores do not name the on-board LED
#endif

// The slave's map by name: the same names as in the slave sketch.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // holding registers 0..3 of the slave land here
bool bobinasLeidas[4];       // coils 0..3 of the slave land here
uint16_t aEscribir[2];       // these two go to holding registers 2 and 3
uint16_t& valor     = aEscribir[0];   // goes to REG_VALOR (holding register 2)
uint16_t& otroValor = aEscribir[1];   // goes to REG_OTRO_VALOR (holding register 3)
bool bobinasAEscribir[4];    // these four go to coils 0..3
bool listo = false;          // true when setup() found nothing wrong

int8_t lineaLeer = -1;       // the four "lines" of the table, one per question
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;

ModbusRtuMaster maestro(MB_SERIAL, MB_DE_PIN);

#if HAY_CONSOLA
// Prints one line with everything the master knows about the slave.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.print("unit ");
        Serial.print(MB_UNIT);
        Serial.println(" does not answer");
        return;
    }
    Serial.print("registers:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   coils:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   writes accepted: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "yes" : "no");
}
#else
void mostrar() {}            // no console on this board: the LED shows the result
#endif

void setup() {
#if HAY_CONSOLA
    Serial.begin(115200);
#endif
    pinMode(MB_LED, OUTPUT);

#if defined(ESP32)
    listo = maestro.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    listo = maestro.begin(MB_BAUD, SERIAL_8E1);
#endif

    // Describe the questions once.  Nothing is sent here: task() sends them, one at a time.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = listo && lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;
}

void loop() {
    if (!listo) {                                        // something in setup() failed:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see A5)
        return;
    }

    maestro.task();                                      // the only place the bus is used

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // goes to holding register 2
    otroValor = 1234;                                    // goes to holding register 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // coil 0: the slave's LED blinks
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // on while it answers

    if (millis() - ultimoMostrar >= MB_PERIODO) {        // once a second, without delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
