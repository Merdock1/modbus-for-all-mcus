/*
 * FirstRtuSlave -- the smallest useful RTU slave: four registers and four coils.
 * Spanish version: examples/es/PrimerEsclavoRtu/
 *
 * This is the slave of docs/GETTING_STARTED.md, part A.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstRtuMaster/ asks it questions over the same RS-485 pair.
 *
 * THE MAP (what a master finds on this board)
 *   holding register 0   seconds since this board started    this board writes it
 *   holding register 1   how many times the master wrote     this board writes it
 *                        registers
 *   holding register 2   a value the master writes            the master writes it
 *   holding register 3   another value the master writes      the master writes it
 *   coil 0               the on-board LED                     the master writes it
 *   coils 1 to 3         free; the master writes them         the master writes them
 *
 * USER SETTINGS: MB_UNIT, MB_BAUD and, on an ESP32, the two pins.
 */
#include <ModbusEasy.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // this slave's address on the bus, 1 to 247, one per device
#endif
#define MB_BAUD 9600         // the same on every device of the bus
#define MB_DE_PIN -1         // -1: a module that turns its driver on by itself;
                             // a MAX485: the pin wired to DE and RE together
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin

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

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // some cores do not name the on-board LED
#endif

// The map by name: each name is the address of one register or one coil.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // holding registers 0, 1, 2 and 3 live here
uint16_t bobinas[BOBINA_TOTAL];   // coils 0, 1, 2 and 3 live here (each one is 0 or 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // another name for registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // another name for registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // coil 0, used like a bool
bool listo = false;               // true when setup() found nothing wrong

ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT, MB_DE_PIN);

// The library calls this after the master wrote.  Optional: delete it and its line in
// setup() and the slave still works.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    pinMode(MB_LED, OUTPUT);

    listo = esclavo.holding(0, registros, REG_TOTAL);   // holding registers 0..3 are this array
    listo = esclavo.coils(0, bobinas, BOBINA_TOTAL) && listo;   // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

#if defined(ESP32)
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX) && listo;
#else
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1) && listo;
#endif
}

void loop() {
    if (!listo) {                                        // something in setup() failed:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see A5)
        return;
    }

    esclavo.task();                                      // answers the master; nothing else uses the bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED
}
