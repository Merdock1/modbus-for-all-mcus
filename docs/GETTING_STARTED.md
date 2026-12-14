# Getting started: your first Modbus slave and master

This guide takes you from nothing to two boards talking Modbus: one **slave** that keeps four
registers and four coils, and one **master** that reads them and writes them.  Part A does it
over a pair of wires (Modbus RTU on RS-485); part B does the same over WiFi (Modbus TCP).

Every step shows the piece of code it adds.  The finished sketches are in the library's
examples, so you can also open them from the Arduino IDE instead of copying:

| | Slave | Master |
|---|---|---|
| Part A, RTU | `FirstRtuSlave` | `FirstRtuMaster` |
| Part A, RTU with the USB free on a Uno or Nano (A6) | `FirstRtuSlaveSoftSerial` | `FirstRtuMasterSoftSerial` |
| Part B, TCP | `FirstTcpSlave` | `FirstTcpMaster` |

Spanish versions: `es/PrimerEsclavoRtu`, `es/PrimerMaestroRtu`,
`es/PrimerEsclavoRtuSoftSerial`, `es/PrimerMaestroRtuSoftSerial`, `es/PrimerEsclavoTcp`,
`es/PrimerMaestroTcp`, and this guide in [docs/es/GETTING_STARTED.md](es/GETTING_STARTED.md).

## 0. Before you start

**What you need**

- Part A: two boards from the table in A1 (for example two Arduino Uno or Nano, an ESP32 and a
  Nano, or an STM32 Black Pill (F411) and an ESP32-S3), two RS-485
  modules, two wires twisted together, and two 120 ohm resistors (many modules already have
  one).
- Part B: two ESP32 or ESP8266 boards and a WiFi network of 2.4 GHz.
- The Arduino IDE 2, with the package of your boards installed (ESP32, ESP8266 or STM32 come
  from *Tools → Board → Boards Manager*; the Mega is in the AVR package that comes installed).
  For an RP2040 install the **Earle Philhower** package, not the official Mbed one: first add
  its index in *File → Preferences → Additional boards manager URLs*, as its
  [installation guide](https://github.com/earlephilhower/arduino-pico#installation) says, then
  install it from the Boards Manager and pick *Waveshare RP2040 Zero* (or your board) in
  *Tools → Board*.  Why not Mbed: [PLATFORMS.md](PLATFORMS.md).

**Tested on boards:** part A with an STM32F411 slave and an ESP32-S3 master; A6 with a Nano
slave; the same part A sketches as slave and as master on a Mega 2560 and on an RP2040 Zero;
part B with an ESP32-S3 slave and an ESP32-CAM master.

**Three things of the IDE you will use**

- **Upload a sketch:** pick your board in *Tools → Board* and its port in *Tools → Port*, and
  press **Upload** (the arrow).
- **Serial monitor:** *Tools → Serial Monitor*; the speed is chosen at the bottom right (in
  this guide, 115200).
- **Open an example:** *File → Examples → Modbus for All MCUs*.

**Install the library**

1. On the library's GitHub page, *Code → Download ZIP*.
2. In the Arduino IDE, *Sketch → Include Library → Add .ZIP Library…* and choose that file.
3. Check: *File → Examples → Modbus for All MCUs* now lists `FirstRtuSlave` and the others.

With PlatformIO, add `lib_deps = https://github.com/Merdock1/modbus-for-all-mcus.git` to
`platformio.ini`.

## 1. Five words

| Word | Meaning |
|---|---|
| **master** (client) | the device that asks.  There is one master on an RS-485 bus. |
| **slave** (server) | the device that answers.  It never speaks unless asked. |
| **unit** | the slave's address on an RS-485 bus: a number from 1 to 247, different for each slave. |
| **holding register** | a 16-bit number (0 to 65535) that the master can read and write. |
| **coil** | one bit (0 or 1) that the master can read and write; usually an output. |

Addresses start at 0 in this library, as they travel on the wire.  Many programs show the
same holding register 0 as "40001" and coil 0 as "00001": it is the same register, written
another way.

## 2. The map

Before writing code, decide what the slave offers.  The slave of this guide has this map:

| Address | What it holds | Who writes it |
|---|---|---|
| holding register 0 | seconds since the slave started | the slave |
| holding register 1 | how many times the master wrote registers | the slave |
| holding register 2 | a value the master writes | the master |
| holding register 3 | another value the master writes | the master |
| coil 0 | the slave's on-board LED | the master |
| coils 1 to 3 | free | the master |

The master will read the four registers and the four coils, and write registers 2 and 3 and
the four coils.  Coil 0 changes every second, so **the slave's LED blinks: that is the sign
that everything works**.

---

# Part A — Modbus RTU over RS-485

## A1. Wire the two boards

Each board talks to its RS-485 module through a serial port, and the two modules talk to
each other through two wires called **A** and **B**.

| Board | Serial port of the bus | RX (to RO of the module) | TX (to DI of the module) |
|---|---|---|---|
| Uno, Nano | `Serial` | pin 0 | pin 1 |
| Mega 2560 | `Serial1` (the USB stays free for the monitor) | pin 19 | pin 18 |
| RP2040 Zero (Earle Philhower core, see `docs/PLATFORMS.md`) | `Serial1` (the USB stays free) | GP1 | GP0 |
| ESP32, ESP32-S3 | `Serial1` | GPIO18 | GPIO17 |
| ESP8266 (NodeMCU) | `Serial` | RX | TX |
| STM32 Black Pill | `Serial1` | PA10 | PA9 |

Then:

- **A to A and B to B** between the two modules, with the two wires twisted together.
- **GND to GND** between the two boards.
- A 120 ohm resistor between A and B **at each end** of the pair.  Many modules already have
  it: a small resistor marked **121**.  If your module has it, do not add another one.
- **The module's direction.**  A module with only RX, TX, VCC and GND changes direction by
  itself: nothing to do.  A MAX485 module has two more pins, DE and RE: join them, connect
  them to a free pin of the board (for example pin 2) and write that pin in `MB_DE_PIN`, in
  the settings of both sketches.  With `-1` a MAX485 never transmits.
- **Power for each module:** VCC to the 5 V of its board (to the 3.3 V on an ESP32, an RP2040 or an
  STM32, with a 3.3 V module such as MAX3485 or SP3485) and GND to GND.  Never join a 5 V board and a
  3.3 V board directly: the modules go between them.

On a Uno or a Nano, pins 0 and 1 are also the USB cable.  **Unplug the module's RO wire while
you upload**, and plug it back afterwards.  If you want the serial monitor while the bus
works, read A6: the bus can go to two other pins.

## A2. The slave, step by step

**Step 1 — the library.**  The easy layer is enough for a slave and a master:

```cpp
#include <ModbusEasy.h>
```

**Step 2 — your settings.**  Everything you may need to change is in one block at the top.
`MB_UNIT` is this slave's address; every slave on the bus needs a different one.  `MB_BAUD`
must be the same on every device.  `MB_DE_PIN` stays `-1` unless your module is a MAX485
(see A1).  `MB_LED` is the LED the slave lights with coil 0.  The block also picks the serial
port of the table in A1, so the same sketch works on every board:

```cpp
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
```

**Step 3 — where the registers live, and their names.**  The registers and the coils are two
ordinary arrays of your program: `registros[0] = 7;` *is* writing holding register 0.  Coils
are `uint16_t` too, one per element, holding 0 or 1.

To avoid mixing up numbers, the map gets names:

- the `enum` counts from 0 (`REG_SEGUNDOS` = 0, `REG_ESCRITURAS` = 1…) and `REG_TOTAL` is how
  many there are;
- `segundos` and `escrituras` are other names for `registros[0]` and `registros[1]`
  (*references*: the same memory);
- `led` is coil 0, read as a `bool`;
- `listo` says whether `setup()` went well.

```cpp
// The map by name: each name is the address of one register or one coil.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // holding registers 0, 1, 2 and 3 live here
uint16_t bobinas[BOBINA_TOTAL];   // coils 0, 1, 2 and 3 live here (each one is 0 or 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // another name for registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // another name for registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // coil 0, used like a bool
bool listo = false;               // true when setup() found nothing wrong
```

**Step 4 — the slave.**  One object: which serial port, which unit number, and the direction
pin of A1.

```cpp
ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT, MB_DE_PIN);
```

**Step 5 — know when the master wrote (optional).**  The library calls this function after
each write of the master.  Here it counts register writes in holding register 1, so the
master can see that its writes arrive.

```cpp
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}
```

**Step 6 — `setup()`.**  Hand the two arrays to the slave (address of the first one, the
array, how many), register the optional function, and open the port.  `holding()`, `coils()`
and `begin()` answer `true` when they went right, and `listo` keeps all three.  `SERIAL_8E1` is
8 data bits, **even parity** and 1 stop bit: the default format of Modbus serial.  On an ESP32
its two pins go here too.

```cpp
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
```

**Step 7 — `loop()`.**  If `setup()` failed, the LED blinks fast and the slave does not
answer (see A5).  Otherwise `task()` serves the master.  It must run on every pass, so nothing
in `loop()` may sit waiting: that is why there is no `delay()`.  The other two lines are your
program: **publishing** a value is assigning it, and **using** what the master wrote is reading
it.

```cpp
void loop() {
    if (!listo) {                                        // something in setup() failed:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see A5)
        return;
    }

    esclavo.task();                                      // answers the master; nothing else uses the bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED
}
```

The complete slave, the same as *File → Examples → Modbus for All MCUs → FirstRtuSlave*:

<details>
<summary>FirstRtuSlave.ino</summary>

<!-- sketch: examples/FirstRtuSlave/FirstRtuSlave.ino -->
```cpp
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
```

</details>

Upload it to the first board.  Alone it does nothing visible: a slave waits to be asked.

## A3. The master, step by step

**Step 1 — the same library, and the settings.**  `MB_UNIT` here is the unit of the slave
to ask, so it must match the slave's.  `MB_PERIODO` is how often the master asks.

```cpp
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
```

**Step 2 — where the answers land, and what to send.**  The same names as the slave
(`REG_VALOR`, not "register 2").  Four arrays: two receive what is read and two hold what is
written.  `valor` and `otroValor` are the two values it writes.  On the master coils are
`bool`.

**Mind the indexes:** `aEscribir` has two elements and step 4 ties it to registers 2 and 3.
So `aEscribir[0]` goes to register 2 and `aEscribir[1]` to register 3.  `aEscribir[2]` does
not exist.

```cpp
// The slave's map by name: the same names as in the slave sketch.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // holding registers 0..3 of the slave land here
bool bobinasLeidas[4];       // coils 0..3 of the slave land here
uint16_t aEscribir[2];       // these two go to holding registers 2 and 3
uint16_t& valor     = aEscribir[0];   // goes to REG_VALOR (holding register 2)
uint16_t& otroValor = aEscribir[1];   // goes to REG_OTRO_VALOR (holding register 3)
bool bobinasAEscribir[4];    // these four go to coils 0..3
bool listo = false;          // true when setup() found nothing wrong
```

**Step 3 — the master.**  `MB_DE_PIN` is the setting of A1: `-1` for a module that changes
direction by itself, the pin wired to DE and RE for a MAX485.

```cpp
ModbusRtuMaster maestro(MB_SERIAL, MB_DE_PIN);
```

**Step 4 — describe the questions once, in `setup()`.**  Each call adds a *line* to a table:
unit, first address, how many, array, and every how many milliseconds.  Nothing is sent yet.
Each call returns its line number, or `-1` if the table is full (it has 4 lines; for more,
`MODBUS_EASY_POLLS` in [API.md](API.md)).  `listo` collects it all.

```cpp
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = listo && lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;
```

**Step 5 — `loop()`.**  If `setup()` failed, the LED blinks fast and nothing is sent.
Otherwise `task()` sends the questions one at a time and stores each answer in its array.  To
write another value, change the array: the next turn of its line takes it.  `ok(line)` says
whether the last answer of that line arrived right.

```cpp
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
```

The complete master (*File → Examples → Modbus for All MCUs → FirstRtuMaster*):

<details>
<summary>FirstRtuMaster.ino</summary>

<!-- sketch: examples/FirstRtuMaster/FirstRtuMaster.ino -->
```cpp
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
```

</details>

Upload it to the second board.  A master on a board whose only serial port is the bus (Uno,
Nano, ESP8266) has no console: there its on-board LED shows the result.

## A4. Try it

Power both boards.  What you should see:

- **The slave's LED changes every second** (one second on, one off).  The master writes coil 0, the slave turns it
  into its LED.  On some boards the on-board LED is not a plain LED (on an ESP32-S3 DevKit it
  is an RGB LED that may not respond): if yours does not blink, put an LED with a 330 ohm
  resistor between a free pin and GND, and write that pin in the slave's `MB_LED`.  On an
  RP2040 Zero the on-board LED is an RGB NeoPixel on GP16 that `digitalWrite()` cannot drive,
  and the sketches use GP2: put the LED and its resistor on GP2.
- **On the master**, with an ESP32, a Mega or an RP2040 and the serial monitor at 115200 baud
  (the speed of the monitor; the bus stays at 9600), one line per second:

  ```
  registers: 25 24 25 1234   coils: 0 1 0 1   writes accepted: yes
  ```

  The first number is the slave's seconds and grows about one per line.  The second counts
  the master's writes and grows too.  The third is what the master wrote in register 2 (its
  own seconds), the fourth is the 1234 it wrote in register 3.  The coils are the ones the
  master wrote: the first one changes between 0 and 1 every second.  The master prints at its
  own pace, not at the pace of the answers, so now and then a number repeats or jumps by two.
- **On a master without console**, its on-board LED stays on while the slave answers.

## A5. If it does not work

Go down this list in order; most problems are in the first three lines.

| You see | Check |
|---|---|
| a LED blinks fast, several times a second | `setup()` of that board failed.  With the sketches as they come it does not happen.  If you changed them: on the slave, too many arrays or two that share addresses (`MODBUS_EASY_BLOCKS`); on the master, more than 4 lines (`MODBUS_EASY_POLLS`).  See [API.md](API.md). |
| `unit 1 does not answer` | GND joined between the boards; A to A and B to B (try swapping them: it is the most common mistake); the module powered. |
| still no answer | The same `MB_BAUD` and the same serial format on both (`SERIAL_8E1` as in A2 and A3; `SERIAL_8N1` on every device in A6); the master's `MB_UNIT` equal to the slave's. |
| works with the USB cable out, not with it in | On a Uno or a Nano, pins 0 and 1 are shared with USB: the serial monitor must stay closed and the module's RO wire out while uploading.  To keep the monitor, see A6. |
| answers sometimes | The 120 ohm resistors at the two ends; a long pair twisted; only one master on the bus. |
| reads work, `writes accepted: no` | The master writes an address the slave does not have (the slave of this guide has registers and coils 0 to 3 only). |
| nothing on the console (ESP32, Mega, RP2040) | The serial monitor at 115200 baud (the speed of the monitor, not of the bus), on the port of the USB cable. |
| the master's line is right, the slave's LED does not blink | The board's LED may not be a plain LED: an LED and a 330 ohm resistor on a free pin, and that pin in `MB_LED`. |

## A6. Keep the USB for the serial monitor (Uno, Nano)

A Uno or a Nano has **one** hardware serial port, and the USB cable uses it.  With the
RS-485 module on pins 0 and 1 you lose the serial monitor, and you have to unplug the
module to upload.  When you are learning you want the opposite: the monitor open to see
what your program does.

**SoftwareSerial** makes a second serial port in software, on any two pins.  The bus goes
there, and the USB stays for uploading and for `Serial.print()`.  The library brings two
sketches ready for that: `FirstRtuSlaveSoftSerial` and `FirstRtuMasterSoftSerial`.

**The price — read it before you wire.**

- SoftwareSerial can only send **8N1**: no parity, one stop bit.  Modbus asks for 8E1, or
  8N2 when there is no parity (*MODBUS over Serial Line* V1.02, 2.5.1).  So **every device
  on that bus must be set to 8N1**: in the sketch of the other board change `SERIAL_8E1` to
  `SERIAL_8N1`.  A bus with some devices at 8E1 and others at 8N1 does not work reliably.
- That makes the bus **not standard**.  It is fine for learning between your own boards.
  For a real installation, or to talk to a device you did not program, use a hardware
  serial port: an ESP32, an STM32 or an Arduino Mega have more than one.
- Speed: measured on a Nano up to 57600 baud without errors, and errors at 115200.  Stay at
  9600.

**Wiring:** the same as A1, but the module goes to two other pins:

| Module | Uno, Nano |
|---|---|
| RO | pin 2 (`MB_RX`) |
| DI | pin 3 (`MB_TX`) |
| DE and RE joined (MAX485 only) | a free pin, for example 4, written in `MB_DE_PIN` of both sketches |

If your MAX485 brings DE and RE out on separate pins, join them with a short wire.  With RE
loose the receiver stays off: the slave never answers and the only sign is
`unit 1 does not answer` on the master.

**What changes in the slave.**  The SoftwareSerial library:

```cpp
#include <SoftwareSerial.h>        // AVR only; elsewhere the #error above comes first
```

The two pins of the bus are settings, so you can use others:

```cpp
#ifndef MB_RX
  #define MB_RX 2            // receives: wire it to RO of the RS-485 module
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmits: wire it to DI of the RS-485 module
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: a module that turns its driver on by itself;
#endif                       // a MAX485: the pin wired to DE and RE together
```

The port is now an object of your program, `bus`, and the slave receives it with the speed
(the library cannot ask SoftwareSerial what speed it runs at):

```cpp
SoftwareSerial bus(MB_RX, MB_TX);                        // the second serial port, in software
ModbusRtuSlave esclavo(bus, MB_UNIT, MB_BAUD, MB_DE_PIN);
```

In `setup()`, `Serial` is the monitor, and the bus is opened on its own:

```cpp
    bus.begin(MB_BAUD);                  // SoftwareSerial is always 8N1
    listo = esclavo.begin(MB_BAUD) && listo;
```

And since the monitor is free, the slave prints once a second what the master left in its
registers and coils — that is debugging:

```cpp
void mostrar() {
    Serial.print("registers:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(registros[i]); }
    Serial.print("   coils:");
    for (uint8_t i = 0; i < BOBINA_TOTAL; i++) { Serial.print(' '); Serial.print(bobinas[i]); }
    Serial.println();
}
```

**What changes in the master** is the same: `bus`, and the master built from it.

```cpp
ModbusRtuMaster maestro(bus, MB_BAUD, MB_DE_PIN);
```

<details>
<summary>FirstRtuSlaveSoftSerial.ino</summary>

<!-- sketch: examples/FirstRtuSlaveSoftSerial/FirstRtuSlaveSoftSerial.ino -->
```cpp
/*
 * FirstRtuSlaveSoftSerial -- FirstRtuSlave on a Uno or a Nano, with the bus on two other
 * pins so the USB cable stays free for uploading and for the serial monitor.
 * Spanish version: examples/es/PrimerEsclavoRtuSoftSerial/
 *
 * This is the slave of docs/GETTING_STARTED.md, section A6.  The map is the one of
 * FirstRtuSlave: holding registers 0..3 and coils 0..3.  On top of that it prints, once a
 * second, what the master left in them, so you can watch it from the serial monitor
 * (115200 baud).
 *
 * THE PRICE OF SOFTWARESERIAL
 *   SoftwareSerial can only send 8N1 (no parity, one stop bit).  Modbus asks for 8E1, or 8N2
 *   without parity (MODBUS over Serial Line V1.02, 2.5.1).  So every device on this bus must
 *   be set to 8N1: in the other board's sketch, change SERIAL_8E1 to SERIAL_8N1.  Good for
 *   learning between your own boards; for a real installation use a hardware serial port.
 *   Up to 57600 baud measured on a Nano; 9600 is the safe choice.
 *
 * USER SETTINGS: MB_UNIT, MB_BAUD, the two bus pins and, for a MAX485, MB_DE_PIN.
 */
#include <ModbusEasy.h>
#if !defined(__AVR__)
  #error "This sketch is for a Uno or a Nano. Other boards have a second hardware port: use FirstRtuSlave."
#endif
#include <SoftwareSerial.h>        // AVR only; elsewhere the #error above comes first

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // this slave's address on the bus, 1 to 247, one per device
#endif
#define MB_BAUD 9600         // the same on every device of the bus; 57600 at most here
#ifndef MB_RX
  #define MB_RX 2            // receives: wire it to RO of the RS-485 module
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmits: wire it to DI of the RS-485 module
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: a module that turns its driver on by itself;
#endif                       // a MAX485: the pin wired to DE and RE together
#define MB_LED LED_BUILTIN   // the LED that shows coil 0
// ------------------------------------------------------------------------------------

// The map by name: each name is the address of one register or one coil.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // holding registers 0, 1, 2 and 3 live here
uint16_t bobinas[BOBINA_TOTAL];   // coils 0, 1, 2 and 3 live here (each one is 0 or 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // another name for registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // another name for registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // coil 0, used like a bool
bool listo = false;               // true when setup() found nothing wrong
uint32_t ultimoMostrar = 0;

SoftwareSerial bus(MB_RX, MB_TX);                        // the second serial port, in software
ModbusRtuSlave esclavo(bus, MB_UNIT, MB_BAUD, MB_DE_PIN);

// The library calls this after the master wrote.  Optional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

// Prints what the registers and the coils hold right now.
void mostrar() {
    Serial.print("registers:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(registros[i]); }
    Serial.print("   coils:");
    for (uint8_t i = 0; i < BOBINA_TOTAL; i++) { Serial.print(' '); Serial.print(bobinas[i]); }
    Serial.println();
}

void setup() {
    Serial.begin(115200);                // the USB: serial monitor, not the bus
    Serial.print("slave ready, unit ");
    Serial.println(MB_UNIT);
    pinMode(MB_LED, OUTPUT);

    listo = esclavo.holding(0, registros, REG_TOTAL);   // holding registers 0..3 are this array
    listo = esclavo.coils(0, bobinas, BOBINA_TOTAL) && listo;   // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

    bus.begin(MB_BAUD);                  // SoftwareSerial is always 8N1
    listo = esclavo.begin(MB_BAUD) && listo;
}

void loop() {
    if (!listo) {                                        // something in setup() failed:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see A5)
        return;
    }

    esclavo.task();                                      // answers the master; nothing else uses the bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED

    if (millis() - ultimoMostrar >= 1000) {              // once a second, without delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

</details>

<details>
<summary>FirstRtuMasterSoftSerial.ino</summary>

<!-- sketch: examples/FirstRtuMasterSoftSerial/FirstRtuMasterSoftSerial.ino -->
```cpp
/*
 * FirstRtuMasterSoftSerial -- FirstRtuMaster on a Uno or a Nano, with the bus on two other
 * pins so the USB cable stays free for uploading and for the serial monitor.
 * Spanish version: examples/es/PrimerMaestroRtuSoftSerial/
 *
 * This is the master of docs/GETTING_STARTED.md, section A6.  It asks the same questions as
 * FirstRtuMaster and prints the same line once a second on the serial monitor (115200 baud).
 *
 * THE PRICE OF SOFTWARESERIAL
 *   SoftwareSerial can only send 8N1 (no parity, one stop bit).  Modbus asks for 8E1, or 8N2
 *   without parity (MODBUS over Serial Line V1.02, 2.5.1).  So every device on this bus must
 *   be set to 8N1: in the other board's sketch, change SERIAL_8E1 to SERIAL_8N1.  Good for
 *   learning between your own boards; for a real installation use a hardware serial port.
 *   Up to 57600 baud measured on a Nano; 9600 is the safe choice.
 *
 * USER SETTINGS: MB_UNIT, MB_BAUD, the two bus pins and, for a MAX485, MB_DE_PIN.
 */
#include <ModbusEasy.h>
#if !defined(__AVR__)
  #error "This sketch is for a Uno or a Nano. Other boards have a second hardware port: use FirstRtuMaster."
#endif
#include <SoftwareSerial.h>        // AVR only; elsewhere the #error above comes first

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // the slave to talk to; FirstRtuSlave uses 1
#endif
#define MB_BAUD 9600         // the same on every device of the bus; 57600 at most here
#ifndef MB_RX
  #define MB_RX 2            // receives: wire it to RO of the RS-485 module
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmits: wire it to DI of the RS-485 module
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: a module that turns its driver on by itself;
#endif                       // a MAX485: the pin wired to DE and RE together
#define MB_LED LED_BUILTIN   // the LED that is on while the slave answers
#define MB_PERIODO 1000      // milliseconds between two rounds of questions
// ------------------------------------------------------------------------------------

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

SoftwareSerial bus(MB_RX, MB_TX);                        // the second serial port, in software
ModbusRtuMaster maestro(bus, MB_BAUD, MB_DE_PIN);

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

void setup() {
    Serial.begin(115200);                // the USB: serial monitor, not the bus
    pinMode(MB_LED, OUTPUT);

    bus.begin(MB_BAUD);                  // SoftwareSerial is always 8N1
    listo = maestro.begin(MB_BAUD);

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
```

</details>

**Try it.**  Two common setups:

- *Slave on a Nano with SoftwareSerial, master on an ESP32 with `FirstRtuMaster`:* in the
  master change `SERIAL_8E1` to `SERIAL_8N1`.  The master's monitor shows the line of A4.
- *Both on Unos or Nanos:* `FirstRtuSlaveSoftSerial` on one and `FirstRtuMasterSoftSerial`
  on the other; both are already 8N1.

The slave's monitor, at 115200 baud, shows first `slave ready, unit 1` and then, once a
second, something like:

```
registers: 37 36 37 1234   coils: 1 1 0 1
```

Registers 2 and 3 and the coils are what the master wrote; registers 0 and 1 are the
slave's own.  If the master says `unit 1 does not answer`, check A5, that **every** device of
the bus is at 8N1, and, with a MAX485, that DE and RE are joined.

## A7. Make it yours

- **More registers:** add a name to the `enum` before `REG_TOTAL`, for example
  `REG_TEMPERATURA`.  The array and `holding()` grow by themselves, because they use
  `REG_TOTAL`.  On the master add the same name in the same place.
- **Registers that are not next to each other (reading and writing):** Modbus reads and writes
  ranges in a row: a first address and a count (MODBUS Application Protocol V1.1b3, 6.3 and
  6.12).  If the range includes an address the device does not have, it answers an error
  (exception 02).  For registers kept apart (voltage in 0, current in 6, setpoint in 12…), one
  line per register:

  ```cpp
  uint16_t tension = 0, corriente = 0;   // registers 0 and 6 of the device: read
  uint16_t consigna = 0, modo = 0;       // registers 12 and 30 of the device: written
  int8_t lineaTension = -1, lineaCorriente = -1, lineaConsigna = -1, lineaModo = -1;

  // in setup():
  lineaTension   = maestro.readHolding(MB_UNIT, 0, 1, &tension, 1000);     // every second
  lineaCorriente = maestro.readHolding(MB_UNIT, 6, 1, &corriente, 1000);
  lineaConsigna  = maestro.writeHolding(MB_UNIT, 12, 1, &consigna, 0);     // 0: on demand
  lineaModo      = maestro.writeHolding(MB_UNIT, 30, 1, &modo, 0);

  // in loop(), when what you want to send changes:
  consigna = 500;
  maestro.request(lineaConsigna);   // pending(lineaConsigna) is true until it is answered
  ```

  - `&tension` is the address of the variable: it works as an array of one.
  - Registers in a row (say 40 and 41) go together in one line, with an array of two.
  - This example uses the 4 lines of the table: it is a sketch of its own, not an addition to
    the master of this guide.  For more lines, `MODBUS_EASY_POLLS` as a build option
    (`build_flags`), not as a `#define` in the sketch ([AVR.md](AVR.md)).
  - One write without the table: `maestro.client().writeSingle(MB_UNIT, 12, 500)` (function
    06).  It returns `false` if the bus is busy: try again on the next pass.  See
    [API.md](API.md).
- **Other kinds of data:** `esclavo.inputs()` for input registers (the master can only read
  them) and `esclavo.discretes()` for discrete inputs (bits the master can only read).
- **Next examples:** `SlaveReadWrite` and `MasterReadWrite` do the same with real inputs and
  outputs, two slaves and a button; [FUNCTION_CODES.md](FUNCTION_CODES.md) explains every
  Modbus function, with the bytes that travel.

---

# Part B — Modbus TCP over WiFi

## B1. What changes

- **No wiring.**  Both boards join the same WiFi network.
- **An IP address instead of a unit.**  The master opens a connection to the slave's IP
  address, port **502**, the Modbus TCP port.  The unit number still travels; when the
  master talks straight to the device the specification recommends 255, and the slave of
  this guide answers any.
- **The WiFi takes a few seconds to connect.**  The sketches do not wait for it in `setup()`:
  `loop()` returns at once until it is up, so nothing blocks.

## B2. The slave

The map, the arrays, the optional function and the two lines of your program are those of
part A.  What changes is the beginning: your WiFi network, and three objects instead of one
— the port that listens on 502, the map (`RegisterBank`, with one block per kind of data),
and the slave.  Unit `0` makes it answer any unit number.

```cpp
// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // your network; never publish the real one
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // the Modbus TCP port
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
// ------------------------------------------------------------------------------------
```

```cpp
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // one block per area: registers and coils
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: answers any unit number
```

In `setup()` the arrays go to the map with `addHolding()` and `addCoils()`, and the WiFi
starts without waiting:

```cpp
void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // holding registers 0..3 are this array
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no waiting here: loop() goes on when it is up
}
```

In `loop()`, nothing happens until the WiFi is up.  The first time it is, the slave starts
listening and **prints its IP address**: write it down, the master needs it.  As in part A,
`listo` keeps whether everything started, and the LED blinks fast if not.

```cpp
void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to serve
    if (!arrancado) {                                    // first pass with WiFi: start once
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("slave ready at ");
        Serial.print(WiFi.localIP());
        Serial.print(", port ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    esclavo.task();                                      // answers the master

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED
}
```

Never publish a sketch with your real network name and password in it.

<details>
<summary>FirstTcpSlave.ino</summary>

<!-- sketch: examples/FirstTcpSlave/FirstTcpSlave.ino -->
```cpp
/*
 * FirstTcpSlave -- the same slave as FirstRtuSlave, reached over WiFi (Modbus TCP).
 * Spanish version: examples/es/PrimerEsclavoTcp/
 *
 * This is the slave of docs/GETTING_STARTED.md, part B.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstTcpMaster/, on another board of the same WiFi network.
 * Boards: ESP32 family and ESP8266.
 *
 * THE MAP (the same as FirstRtuSlave)
 *   holding register 0   seconds since this board started    this board writes it
 *   holding register 1   how many times a master wrote        this board writes it
 *                        registers
 *   holding register 2   a value the master writes            the master writes it
 *   holding register 3   another value the master writes      the master writes it
 *   coil 0               the on-board LED                     the master writes it
 *   coils 1 to 3         free; the master writes them         the master writes them
 *
 * When the WiFi is up it prints its address on the USB console (115200 baud):
 *     slave ready at 192.168.1.50, port 502
 * That address goes into the master.
 *
 * USER SETTINGS: the WiFi network and its password.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // your network; never publish the real one
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // the Modbus TCP port
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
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
bool listo = false;               // true when starting found nothing wrong

// Three objects instead of the one of the RTU slave: the port, the map and the slave.
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // one block per area: registers and coils
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: answers any unit number

bool arrancado = false;      // the slave starts listening once the WiFi is up

// The library calls this after a master wrote.  Optional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // holding registers 0..3 are this array
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no waiting here: loop() goes on when it is up
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to serve
    if (!arrancado) {                                    // first pass with WiFi: start once
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("slave ready at ");
        Serial.print(WiFi.localIP());
        Serial.print(", port ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    esclavo.task();                                      // answers the master

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED
}
```

</details>

Upload it, open the serial monitor at 115200 baud and wait for the line
`slave ready at …, port 502`.

## B3. The master

The arrays, the four lines of the table and the values it writes are those of part A.  In
the settings, besides the network, write **the address the slave printed** in `SLAVE_IP`,
with commas instead of dots:

```cpp
// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // the same network as the slave
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // the address the slave printed
#endif
#define TCP_PORT 502         // the Modbus TCP port
#define MB_UNIT 255          // on TCP straight to the device, 255 (the slave answers any)
#define MB_PERIODO 1000      // milliseconds between two rounds of questions
#define REINTENTO_MS 2000    // milliseconds between two connection attempts
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
// ------------------------------------------------------------------------------------
```

Three objects: the TCP connection, the client that waits for each answer (1000 ms at most),
and the table of questions:

```cpp
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms to wait for each answer
modbus::PollTable maestro(cliente);
```

In `loop()` the new part is the connection: when it is down, the master tries again every two
seconds, not on every pass, because one attempt can take seconds.  The rest is the `loop()` of
part A.

```cpp
void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to ask
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // not on every pass: it can take seconds
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    maestro.task();                                      // sends the questions, one at a time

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
```

<details>
<summary>FirstTcpMaster.ino</summary>

<!-- sketch: examples/FirstTcpMaster/FirstTcpMaster.ino -->
```cpp
/*
 * FirstTcpMaster -- the same master as FirstRtuMaster, talking over WiFi (Modbus TCP).
 * Spanish version: examples/es/PrimerMaestroTcp/
 *
 * This is the master of docs/GETTING_STARTED.md, part B.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstTcpSlave/, on another board of the same WiFi network.
 * Boards: ESP32 family and ESP8266.
 *
 * WHAT IT DOES, ONCE A SECOND
 *   reads   holding registers 0..3 of the slave
 *   reads   coils 0..3 of the slave
 *   writes  holding registers 2..3: its own seconds and the number 1234
 *   writes  coils 0..3: coil 0 changes every second, so the slave's LED blinks
 * It prints what it read on the USB console (115200 baud).  If the connection drops it
 * tries again every two seconds.
 *
 * USER SETTINGS: the WiFi network and its password, and the address the slave printed.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // the same network as the slave
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // the address the slave printed
#endif
#define TCP_PORT 502         // the Modbus TCP port
#define MB_UNIT 255          // on TCP straight to the device, 255 (the slave answers any)
#define MB_PERIODO 1000      // milliseconds between two rounds of questions
#define REINTENTO_MS 2000    // milliseconds between two connection attempts
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
// ------------------------------------------------------------------------------------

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
bool listo = false;          // true when starting found nothing wrong

int8_t lineaLeer = -1;       // the four "lines" of the table, one per question
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;
uint32_t ultimoIntento = 0;
bool arrancado = false;      // the master starts once the WiFi is up

// Three objects instead of the one of the RTU master: the connection, the client and
// the table of questions.
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms to wait for each answer
modbus::PollTable maestro(cliente);

// Prints one line with everything the master knows about the slave.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.println(puerto.connected() ? "the slave does not answer" : "not connected");
        return;
    }
    Serial.print("registers:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   coils:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   writes accepted: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "yes" : "no");
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    // Describe the questions once.  Nothing is sent here: task() sends them, one at a time.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no waiting here: loop() goes on when it is up
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to ask
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // not on every pass: it can take seconds
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    maestro.task();                                      // sends the questions, one at a time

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
```

</details>

## B4. Try it

With the slave running, upload the master and open its serial monitor at 115200 baud.  The
same line as in part A appears once a second:

```
registers: 41 40 41 1234   coils: 1 1 0 1   writes accepted: yes
```

and the slave's LED changes every second.  While it connects, the first lines may say
`not connected`, `the slave does not answer` or `writes accepted: no`; after a few seconds
every line says `yes`.

## B5. If it does not work

| You see | Check |
|---|---|
| a LED blinks fast, several times a second | Something failed while starting: see the same line in A5. |
| the slave never prints its address | Network name and password; the network must be 2.4 GHz. |
| `not connected` | `SLAVE_IP` is the address the slave printed, with commas; both boards on the same network.  Guest networks often forbid one device to reach another. |
| `the slave does not answer` | The slave was restarted and got another address: look at its console again. |
| reads work, `writes accepted: no` | The master writes an address the slave does not have. |

## B6. Ask the slave from a computer (optional)

Any Modbus master program can talk to these slaves.  With
[mbpoll](https://github.com/epsilonrt/mbpoll), for example, `-0` means "addresses start at
0", `-t 4` holding registers, `-t 0` coils:

```
mbpoll -m tcp -a 255 -0 -t 4 -r 0 -c 4 -1 192.168.1.50                       # TCP slave
mbpoll -m rtu -a 1 -b 9600 -P even -0 -t 4 -r 0 -c 4 -1 /dev/ttyUSB0       # RTU slave, through a USB to RS-485 adapter
mbpoll -m tcp -a 255 -0 -t 0 -r 0 -1 192.168.1.50 1                          # write 1 to coil 0
```

On Windows the port is not `/dev/ttyUSB0` but `COM3` or the one Device Manager shows.  On an
RS-485 bus there must be only one master: unplug the master board while the computer asks.
