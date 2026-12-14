# Primeros pasos: tu primer esclavo y tu primer maestro Modbus

Esta guía te lleva de cero a dos placas hablando Modbus: un **esclavo** que guarda cuatro
registros y cuatro bobinas, y un **maestro** que los lee y los escribe.  La parte A lo hace
por un par de cables (Modbus RTU sobre RS-485); la parte B hace lo mismo por WiFi (Modbus
TCP).

Cada paso muestra el pedazo de código que agrega.  Los sketches terminados están entre los
ejemplos de la librería, así que también podés abrirlos desde el IDE de Arduino en lugar de
copiar:

| | Esclavo | Maestro |
|---|---|---|
| Parte A, RTU | `es/PrimerEsclavoRtu` | `es/PrimerMaestroRtu` |
| Parte A, RTU con el USB libre en un Uno o Nano (A6) | `es/PrimerEsclavoRtuSoftSerial` | `es/PrimerMaestroRtuSoftSerial` |
| Parte B, TCP | `es/PrimerEsclavoTcp` | `es/PrimerMaestroTcp` |

Versiones en inglés: `FirstRtuSlave`, `FirstRtuMaster`, `FirstRtuSlaveSoftSerial`,
`FirstRtuMasterSoftSerial`, `FirstTcpSlave`, `FirstTcpMaster`, y
esta guía en [docs/GETTING_STARTED.md](../GETTING_STARTED.md).

## 0. Antes de empezar

**Qué necesitás**

- Parte A: dos placas de la tabla de A1 (por ejemplo dos Arduino Uno o Nano, un ESP32 y un
  Nano, o una STM32 Black Pill (F411) y una ESP32-S3), dos módulos
  RS-485, dos cables trenzados entre sí y dos resistencias de 120 ohm (muchos módulos ya
  traen una).
- Parte B: dos placas ESP32 o ESP8266 y una red WiFi de 2,4 GHz.
- El IDE de Arduino 2, con el paquete de tus placas instalado (ESP32, ESP8266 o STM32 se
  agregan en *Herramientas → Placa → Gestor de placas*; la Mega está en el paquete AVR que
  viene instalado).  Para una RP2040 instalá el paquete de **Earle Philhower**, no el oficial
  Mbed: primero agregá su índice en *Archivo → Preferencias → URLs adicionales del gestor de
  placas*, como dice su [guía de instalación](https://github.com/earlephilhower/arduino-pico#installation),
  después instalalo desde el Gestor de placas y elegí *Waveshare RP2040 Zero* (o tu placa) en
  *Herramientas → Placa*.  Por qué no Mbed: [PLATFORMS.md](PLATFORMS.md).

**Probado en placa:** parte A con una STM32F411 de esclavo y una ESP32-S3 de maestro; A6 con un
Nano de esclavo; los mismos sketches de la parte A, de esclavo y de maestro, en una Mega 2560 y
en una RP2040 Zero; parte B con una ESP32-S3 de esclavo y una ESP32-CAM de maestro.

**Tres cosas del IDE que vas a usar**

- **Cargar un sketch:** elegí tu placa en *Herramientas → Placa* y su puerto en
  *Herramientas → Puerto*, y apretá **Subir** (la flecha).
- **Monitor serie:** *Herramientas → Monitor serie*; abajo a la derecha elegís la velocidad
  (en esta guía, 115200).
- **Abrir un ejemplo:** *Archivo → Ejemplos → Modbus for All MCUs*.

**Instalar la librería**

1. En la página de GitHub de la librería, *Code → Download ZIP*.
2. En el IDE de Arduino, *Programa → Incluir librería → Añadir biblioteca .ZIP…* y elegí ese
   archivo.
3. Comprobá: *Archivo → Ejemplos → Modbus for All MCUs* ahora muestra `es/PrimerEsclavoRtu` y
   los demás.

Con PlatformIO, agregá `lib_deps = https://github.com/Merdock1/modbus-for-all-mcus.git` a
`platformio.ini`.

## 1. Cinco palabras

| Palabra | Qué es |
|---|---|
| **maestro** (cliente) | el equipo que pregunta.  En un bus RS-485 hay un solo maestro. |
| **esclavo** (servidor) | el equipo que contesta.  Nunca habla si no le preguntan. |
| **unidad** | la dirección del esclavo en un bus RS-485: un número de 1 a 247, distinto para cada esclavo. |
| **registro holding** | un número de 16 bits (0 a 65535) que el maestro puede leer y escribir. |
| **bobina** | un bit (0 o 1) que el maestro puede leer y escribir; normalmente una salida. |

En esta librería las direcciones empiezan en 0, como viajan por el cable.  Muchos programas
muestran ese mismo registro holding 0 como "40001" y la bobina 0 como "00001": es el mismo
registro, escrito de otra manera.

## 2. El mapa

Antes de escribir código, decidí qué ofrece el esclavo.  El esclavo de esta guía tiene este
mapa:

| Dirección | Qué guarda | Quién la escribe |
|---|---|---|
| registro holding 0 | segundos desde que arrancó el esclavo | el esclavo |
| registro holding 1 | cuántas veces el maestro escribió registros | el esclavo |
| registro holding 2 | un valor que escribe el maestro | el maestro |
| registro holding 3 | otro valor que escribe el maestro | el maestro |
| bobina 0 | el LED de la placa del esclavo | el maestro |
| bobinas 1 a 3 | libres | el maestro |

El maestro va a leer los cuatro registros y las cuatro bobinas, y a escribir los registros 2
y 3 y las cuatro bobinas.  La bobina 0 cambia cada segundo, así que **el LED del esclavo
parpadea: esa es la señal de que todo funciona**.

---

# Parte A — Modbus RTU sobre RS-485

## A1. Cablear las dos placas

Cada placa habla con su módulo RS-485 por un puerto serie, y los dos módulos hablan entre sí
por dos cables que se llaman **A** y **B**.

| Placa | Puerto serie del bus | RX (a RO del módulo) | TX (a DI del módulo) |
|---|---|---|---|
| Uno, Nano | `Serial` | pin 0 | pin 1 |
| Mega 2560 | `Serial1` (el USB queda libre para el monitor) | pin 19 | pin 18 |
| RP2040 Zero (núcleo de Earle Philhower, ver `docs/es/PLATFORMS.md`) | `Serial1` (el USB queda libre) | GP1 | GP0 |
| ESP32, ESP32-S3 | `Serial1` | GPIO18 | GPIO17 |
| ESP8266 (NodeMCU) | `Serial` | RX | TX |
| STM32 Black Pill | `Serial1` | PA10 | PA9 |

Después:

- **A con A y B con B** entre los dos módulos, con los dos cables trenzados entre sí.
- **GND con GND** entre las dos placas.
- Una resistencia de 120 ohm entre A y B **en cada punta** del par.  Muchos módulos ya la
  traen: es una resistencia chica marcada **121**.  Si tu módulo la trae, no agregues otra.
- **La dirección del módulo.**  Un módulo que solo tiene RX, TX, VCC y GND cambia de dirección
  solo: no hay nada que hacer.  Un módulo MAX485 tiene dos pines más, DE y RE: unilos,
  conectalos a un pin libre de la placa (por ejemplo el 2) y escribí ese pin en `MB_DE_PIN`,
  en los ajustes de los dos sketches.  Con `-1` un MAX485 nunca transmite.
- **Alimentación de cada módulo:** VCC al 5 V de su placa (al 3,3 V en un ESP32, un STM32 o una RP2040,
  con un módulo de 3,3 V, como MAX3485 o SP3485) y GND al GND.  Nunca unas directamente una placa de 5 V
  con una de 3,3 V: entre ellas van los módulos.

En un Uno o un Nano, los pines 0 y 1 son también el cable USB.  **Desconectá el cable RO del
módulo mientras cargás el programa**, y volvé a conectarlo después.  Si querés el monitor
serie mientras anda el bus, leé A6: el bus puede ir a otros dos pines.

## A2. El esclavo, paso a paso

**Paso 1 — la librería.**  La capa fácil alcanza para un esclavo y un maestro:

```cpp
#include <ModbusEasy.h>
```

**Paso 2 — tus ajustes.**  Todo lo que puede hacer falta cambiar está en un bloque arriba de
todo.  `MB_UNIT` es la dirección de este esclavo; cada esclavo del bus necesita una distinta.
`MB_BAUD` tiene que ser la misma en todos los equipos.  `MB_DE_PIN` queda en `-1` salvo que
tu módulo sea un MAX485 (ver A1).  `MB_LED` es el LED que el esclavo prende con la bobina 0.
El bloque también elige el puerto serie de la tabla de A1, así el mismo sketch sirve en todas
las placas:

```cpp
// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // dirección de este esclavo en el bus, de 1 a 247, una por equipo
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus
#define MB_DE_PIN -1         // -1: un módulo que prende su transmisor solo;
                             // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre

#if defined(ESP32)
  #define MB_SERIAL Serial1  // la consola USB queda libre
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 recibe (a RO del módulo RS-485)
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 transmite (a DI del módulo RS-485)
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1  // PA10 recibe, PA9 transmite (Black Pill)
#elif defined(ARDUINO_AVR_MEGA2560)
  #define MB_SERIAL Serial1  // el pin 19 recibe, el pin 18 transmite; el USB queda libre
#elif defined(ARDUINO_ARCH_MBED) && (defined(ARDUINO_ARCH_MBED_RP2040) || defined(TARGET_RP2040))
  #error "RP2040 con el núcleo Mbed: RTU no funciona ahí. Instalá el núcleo de Earle Philhower (docs/es/PLATFORMS.md)"
#elif defined(ARDUINO_ARCH_RP2040)
  #define MB_SERIAL Serial1  // GP1 recibe, GP0 transmite (núcleo de Earle Philhower); USB libre
#else
  #define MB_SERIAL Serial   // Uno, Nano, ESP8266: el pin 0 recibe, el pin 1 transmite
#endif
// ------------------------------------------------------------------------------------
```

**Paso 3 — dónde viven los registros, y sus nombres.**  Los registros y las bobinas son dos
arreglos comunes de tu programa: `registros[0] = 7;` *es* escribir el registro holding 0.  Las
bobinas también son `uint16_t`, una por elemento, con 0 o 1.

Para no confundir números, el mapa lleva nombres:

- el `enum` numera desde 0 (`REG_SEGUNDOS` = 0, `REG_ESCRITURAS` = 1…) y `REG_TOTAL` es
  cuántos hay;
- `segundos` y `escrituras` son otros nombres para `registros[0]` y `registros[1]`
  (*referencias*: la misma memoria);
- `led` es la bobina 0, leída como un `bool`;
- `listo` dice si `setup()` salió bien.

```cpp
// El mapa con nombres: cada nombre es la dirección de un registro o de una bobina.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[BOBINA_TOTAL];   // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // otro nombre para registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // otro nombre para registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // la bobina 0, se usa como un bool
bool listo = false;               // true si setup() no encontró nada mal
```

**Paso 4 — el esclavo.**  Un objeto: qué puerto serie, qué número de unidad y el pin de
dirección de A1.

```cpp
ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT, MB_DE_PIN);
```

**Paso 5 — enterarte de que el maestro escribió (opcional).**  La librería llama a esta
función después de cada escritura del maestro.  Acá cuenta las escrituras de registros en el
registro holding 1, así el maestro puede ver que sus escrituras llegan.

```cpp
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}
```

**Paso 6 — `setup()`.**  Le pasás los dos arreglos al esclavo (dirección del primero, el
arreglo, cuántos), registrás la función opcional y abrís el puerto.  `holding()`, `coils()` y
`begin()` contestan `true` si salió bien, y `listo` guarda las tres.  `SERIAL_8E1` es 8 bits
de datos, **paridad par** y 1 bit de parada: el formato por defecto de Modbus serie.  En un
ESP32 acá van también sus dos pines.

```cpp
void setup() {
    pinMode(MB_LED, OUTPUT);

    listo = esclavo.holding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = esclavo.coils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

#if defined(ESP32)
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX) && listo;
#else
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1) && listo;
#endif
}
```

**Paso 7 — `loop()`.**  Si `setup()` falló, el LED parpadea rápido y el esclavo no contesta
(ver A5).  Si no, `task()` atiende al maestro.  Tiene que correr en cada vuelta, así que nada
en `loop()` puede quedarse esperando: por eso no hay `delay()`.  Las otras dos líneas son tu
programa: **publicar** un valor es asignarlo, y **usar** lo que escribió el maestro es leerlo.

```cpp
void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    esclavo.task();                                      // contesta al maestro; nada más usa el bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED
}
```

El esclavo completo, el mismo de *Archivo → Ejemplos → Modbus for All MCUs → es →
PrimerEsclavoRtu*:

<details>
<summary>PrimerEsclavoRtu.ino</summary>

<!-- sketch: examples/es/PrimerEsclavoRtu/PrimerEsclavoRtu.ino -->
```cpp
/*
 * PrimerEsclavoRtu -- el esclavo RTU útil más chico: cuatro registros y cuatro bobinas.
 * Versión en inglés: examples/FirstRtuSlave/
 *
 * Es el esclavo de docs/es/GETTING_STARTED.md, parte A.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerMaestroRtu/ le pregunta por el mismo par RS-485.
 *
 * EL MAPA (lo que un maestro encuentra en esta placa)
 *   registro holding 0   segundos desde que arrancó la placa   lo escribe esta placa
 *   registro holding 1   cuántas veces el maestro escribió     lo escribe esta placa
 *                        registros
 *   registro holding 2   un valor que escribe el maestro        lo escribe el maestro
 *   registro holding 3   otro valor que escribe el maestro      lo escribe el maestro
 *   bobina 0             el LED de la placa                     la escribe el maestro
 *   bobinas 1 a 3        libres; las escribe el maestro         las escribe el maestro
 *
 * AJUSTES DEL USUARIO: MB_UNIT, MB_BAUD y, en un ESP32, los dos pines.
 */
#include <ModbusEasy.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // dirección de este esclavo en el bus, de 1 a 247, una por equipo
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus
#define MB_DE_PIN -1         // -1: un módulo que prende su transmisor solo;
                             // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre

#if defined(ESP32)
  #define MB_SERIAL Serial1  // la consola USB queda libre
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 recibe (a RO del módulo RS-485)
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 transmite (a DI del módulo RS-485)
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1  // PA10 recibe, PA9 transmite (Black Pill)
#elif defined(ARDUINO_AVR_MEGA2560)
  #define MB_SERIAL Serial1  // el pin 19 recibe, el pin 18 transmite; el USB queda libre
#elif defined(ARDUINO_ARCH_MBED) && (defined(ARDUINO_ARCH_MBED_RP2040) || defined(TARGET_RP2040))
  #error "RP2040 con el núcleo Mbed: RTU no funciona ahí. Instalá el núcleo de Earle Philhower (docs/es/PLATFORMS.md)"
#elif defined(ARDUINO_ARCH_RP2040)
  #define MB_SERIAL Serial1  // GP1 recibe, GP0 transmite (núcleo de Earle Philhower); USB libre
#else
  #define MB_SERIAL Serial   // Uno, Nano, ESP8266: el pin 0 recibe, el pin 1 transmite
#endif
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

// El mapa con nombres: cada nombre es la dirección de un registro o de una bobina.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[BOBINA_TOTAL];   // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // otro nombre para registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // otro nombre para registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // la bobina 0, se usa como un bool
bool listo = false;               // true si setup() no encontró nada mal

ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT, MB_DE_PIN);

// La librería la llama después de que el maestro escribió.  Opcional: si la borrás junto
// con su renglón en setup(), el esclavo funciona igual.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    pinMode(MB_LED, OUTPUT);

    listo = esclavo.holding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = esclavo.coils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

#if defined(ESP32)
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX) && listo;
#else
    listo = esclavo.begin(MB_BAUD, SERIAL_8E1) && listo;
#endif
}

void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    esclavo.task();                                      // contesta al maestro; nada más usa el bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED
}
```

</details>

Cargalo en la primera placa.  Solo no hace nada visible: un esclavo espera que le pregunten.

## A3. El maestro, paso a paso

**Paso 1 — la misma librería, y los ajustes.**  Acá `MB_UNIT` es la unidad del esclavo al
que se le pregunta, así que tiene que coincidir con la del esclavo.  `MB_PERIODO` es cada
cuánto pregunta el maestro.

```cpp
// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // el esclavo al que se le pregunta; PrimerEsclavoRtu usa 1
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus
#define MB_DE_PIN -1         // -1: un módulo que prende su transmisor solo;
                             // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas
```

**Paso 2 — dónde llegan las respuestas y qué se manda.**  Los mismos nombres del esclavo
(`REG_VALOR`, no "registro 2").  Cuatro arreglos: dos reciben lo que se lee y dos guardan lo
que se escribe.  `valor` y `otroValor` son los dos valores que escribe.  En el maestro las
bobinas son `bool`.

**Ojo con los índices:** `aEscribir` tiene dos elementos y en el paso 4 se ata a los registros
2 y 3.  Entonces `aEscribir[0]` va al registro 2 y `aEscribir[1]` al registro 3.
`aEscribir[2]` no existe.

```cpp
// El mapa del esclavo con nombres: los mismos que en el sketch del esclavo.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // acá llegan los registros holding 0..3 del esclavo
bool bobinasLeidas[4];       // acá llegan las bobinas 0..3 del esclavo
uint16_t aEscribir[2];       // estos dos van a los registros holding 2 y 3
uint16_t& valor     = aEscribir[0];   // va a REG_VALOR (registro holding 2)
uint16_t& otroValor = aEscribir[1];   // va a REG_OTRO_VALOR (registro holding 3)
bool bobinasAEscribir[4];    // estas cuatro van a las bobinas 0..3
bool listo = false;          // true si setup() no encontró nada mal
```

**Paso 3 — el maestro.**  `MB_DE_PIN` es el ajuste de A1: `-1` para un módulo que cambia de
dirección solo, el pin conectado a DE y RE para un MAX485.

```cpp
ModbusRtuMaster maestro(MB_SERIAL, MB_DE_PIN);
```

**Paso 4 — describir las preguntas una vez, en `setup()`.**  Cada llamada agrega una *línea*
a una tabla: unidad, primera dirección, cuántos, arreglo y cada cuántos milisegundos.  Acá
todavía no se manda nada.  Cada llamada devuelve su número de línea, o `-1` si la tabla está
llena (tiene 4 líneas; para más, `MODBUS_EASY_POLLS` en [API.md](API.md)).  `listo` junta todo.

```cpp
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = listo && lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;
```

**Paso 5 — `loop()`.**  Si `setup()` falló, el LED parpadea rápido y no se manda nada.  Si
no, `task()` manda las preguntas de a una y guarda cada respuesta en su arreglo.  Para escribir
otro valor, cambiás el arreglo: la próxima vuelta de su línea lo lleva.  `ok(línea)` dice si la
última respuesta de esa línea llegó bien.

```cpp
void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    maestro.task();                                      // el único lugar que usa el bus

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // va al registro holding 2
    otroValor = 1234;                                    // va al registro holding 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // bobina 0: parpadea el LED del esclavo
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // prendido mientras contesta

    if (millis() - ultimoMostrar >= MB_PERIODO) {        // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

El maestro completo (*Archivo → Ejemplos → Modbus for All MCUs → es → PrimerMaestroRtu*):

<details>
<summary>PrimerMaestroRtu.ino</summary>

<!-- sketch: examples/es/PrimerMaestroRtu/PrimerMaestroRtu.ino -->
```cpp
/*
 * PrimerMaestroRtu -- el maestro RTU útil más chico: lee y escribe registros y bobinas.
 * Versión en inglés: examples/FirstRtuMaster/
 *
 * Es el maestro de docs/es/GETTING_STARTED.md, parte A.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerEsclavoRtu/, en la otra placa del mismo par RS-485.
 *
 * QUÉ HACE, UNA VEZ POR SEGUNDO
 *   lee       los registros holding 0..3 del esclavo
 *   lee       las bobinas 0..3 del esclavo
 *   escribe   los registros holding 2..3: sus propios segundos y el número 1234
 *   escribe   las bobinas 0..3: la bobina 0 cambia cada segundo, así parpadea el LED del
 *             esclavo
 * En un ESP32 muestra lo leído en la consola USB (115200 baudios).  En una placa cuyo único
 * puerto serie es el bus (Uno, Nano, ESP8266) no hay consola: el LED de la placa queda
 * prendido mientras el esclavo contesta.
 *
 * AJUSTES DEL USUARIO: MB_UNIT, MB_BAUD y, en un ESP32, los dos pines.
 */
#include <ModbusEasy.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // el esclavo al que se le pregunta; PrimerEsclavoRtu usa 1
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus
#define MB_DE_PIN -1         // -1: un módulo que prende su transmisor solo;
                             // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas

#if defined(ESP32)
  #define MB_SERIAL Serial1  // la consola USB queda libre
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 recibe (a RO del módulo RS-485)
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 transmite (a DI del módulo RS-485)
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1  // PA10 recibe, PA9 transmite (Black Pill)
#elif defined(ARDUINO_AVR_MEGA2560)
  #define MB_SERIAL Serial1  // el pin 19 recibe, el pin 18 transmite; el USB queda libre
#elif defined(ARDUINO_ARCH_MBED) && (defined(ARDUINO_ARCH_MBED_RP2040) || defined(TARGET_RP2040))
  #error "RP2040 con el núcleo Mbed: RTU no funciona ahí. Instalá el núcleo de Earle Philhower (docs/es/PLATFORMS.md)"
#elif defined(ARDUINO_ARCH_RP2040)
  #define MB_SERIAL Serial1  // GP1 recibe, GP0 transmite (núcleo de Earle Philhower); USB libre
#else
  #define MB_SERIAL Serial   // Uno, Nano, ESP8266: el pin 0 recibe, el pin 1 transmite
#endif
// ------------------------------------------------------------------------------------

// Solo hay consola donde Serial no es el bus.
#if defined(ESP32) || defined(ARDUINO_AVR_MEGA2560) || defined(ARDUINO_ARCH_RP2040) || \
    (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define HAY_CONSOLA 1
#else
  #define HAY_CONSOLA 0
#endif
#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

// El mapa del esclavo con nombres: los mismos que en el sketch del esclavo.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // acá llegan los registros holding 0..3 del esclavo
bool bobinasLeidas[4];       // acá llegan las bobinas 0..3 del esclavo
uint16_t aEscribir[2];       // estos dos van a los registros holding 2 y 3
uint16_t& valor     = aEscribir[0];   // va a REG_VALOR (registro holding 2)
uint16_t& otroValor = aEscribir[1];   // va a REG_OTRO_VALOR (registro holding 3)
bool bobinasAEscribir[4];    // estas cuatro van a las bobinas 0..3
bool listo = false;          // true si setup() no encontró nada mal

int8_t lineaLeer = -1;       // las cuatro "líneas" de la tabla, una por pregunta
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;

ModbusRtuMaster maestro(MB_SERIAL, MB_DE_PIN);

#if HAY_CONSOLA
// Muestra un renglón con todo lo que el maestro sabe del esclavo.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.print("la unidad ");
        Serial.print(MB_UNIT);
        Serial.println(" no contesta");
        return;
    }
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   escrituras aceptadas: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "si" : "no");
}
#else
void mostrar() {}            // sin consola en esta placa: el LED muestra el resultado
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

    // Se describen las preguntas una vez.  Acá no sale nada: task() las manda, de a una.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = listo && lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;
}

void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    maestro.task();                                      // el único lugar que usa el bus

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // va al registro holding 2
    otroValor = 1234;                                    // va al registro holding 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // bobina 0: parpadea el LED del esclavo
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // prendido mientras contesta

    if (millis() - ultimoMostrar >= MB_PERIODO) {        // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

</details>

Cargalo en la segunda placa.  Un maestro en una placa cuyo único puerto serie es el bus (Uno,
Nano, ESP8266) no tiene consola: ahí el resultado lo muestra el LED de la placa.

## A4. Probarlo

Alimentá las dos placas.  Lo que tenés que ver:

- **El LED del esclavo cambia cada segundo** (un segundo prendido, uno apagado).  El maestro escribe la bobina 0 y el
  esclavo la convierte en su LED.  En algunas placas el LED de la placa no es un LED común (en
  una ESP32-S3 DevKit es un LED RGB que puede no responder): si el tuyo no parpadea, poné un
  LED con una resistencia de 330 ohm entre un pin libre y GND, y escribí ese pin en `MB_LED`
  del esclavo.  En una RP2040 Zero el LED de la placa es un NeoPixel RGB en GP16 que
  `digitalWrite()` no puede manejar, y los sketches usan GP2: poné el LED y su resistencia en GP2.
- **En el maestro**, con un ESP32, una Mega o una RP2040 y el monitor serie a 115200 baudios
  (la velocidad del monitor; el bus sigue a 9600), un renglón por segundo:

  ```
  registros: 25 24 25 1234   bobinas: 0 1 0 1   escrituras aceptadas: si
  ```

  El primer número son los segundos del esclavo y sube más o menos uno por renglón.  El
  segundo cuenta las escrituras del maestro y también sube.  El tercero es lo que el maestro
  escribió en el registro 2 (sus propios segundos), el cuarto es el 1234 que escribió en el
  registro 3.  Las bobinas son las que escribió el maestro: la primera cambia entre 0 y 1 cada
  segundo.  El maestro muestra a su ritmo, no al de las respuestas, así que cada tanto un
  número se repite o salta dos.
- **En un maestro sin consola**, su LED queda prendido mientras el esclavo contesta.

## A5. Si no funciona

Recorré esta lista en orden; la mayoría de los problemas están en las tres primeras filas.

| Ves | Revisá |
|---|---|
| un LED parpadea rápido, varias veces por segundo | Falló `setup()` en esa placa.  Con los sketches como vienen no pasa.  Si los cambiaste: en el esclavo, demasiados arreglos o dos que comparten direcciones (`MODBUS_EASY_BLOCKS`); en el maestro, más de 4 líneas (`MODBUS_EASY_POLLS`).  Ver [API.md](API.md). |
| `la unidad 1 no contesta` | GND unido entre las placas; A con A y B con B (probá invertirlos: es el error más común); el módulo alimentado. |
| sigue sin contestar | La misma `MB_BAUD` y el mismo formato serie en las dos (`SERIAL_8E1` como en A2 y A3; `SERIAL_8N1` en todos los equipos en A6); la `MB_UNIT` del maestro igual a la del esclavo. |
| anda sin el cable USB y no con él | En un Uno o un Nano los pines 0 y 1 se comparten con el USB: el monitor serie tiene que estar cerrado y el cable RO del módulo afuera mientras cargás.  Para conservar el monitor, ver A6. |
| contesta a veces | Las resistencias de 120 ohm en las dos puntas; un par largo trenzado; un solo maestro en el bus. |
| las lecturas andan, `escrituras aceptadas: no` | El maestro escribe una dirección que el esclavo no tiene (el esclavo de esta guía tiene registros y bobinas del 0 al 3 nada más). |
| nada en la consola (ESP32, Mega, RP2040) | El monitor serie a 115200 baudios (la velocidad del monitor, no la del bus), en el puerto del cable USB. |
| el renglón del maestro está bien y el LED del esclavo no parpadea | El LED de la placa puede no ser un LED común: un LED con una resistencia de 330 ohm en un pin libre, y ese pin en `MB_LED`. |

## A6. Dejar el USB para el monitor serie (Uno, Nano)

Un Uno o un Nano tienen **un solo** puerto serie de hardware, y el cable USB lo usa.  Con el
módulo RS-485 en los pines 0 y 1 te quedás sin monitor serie, y tenés que desconectar el
módulo para cargar el programa.  Cuando estás aprendiendo querés lo contrario: el monitor
abierto para ver qué hace tu programa.

**SoftwareSerial** arma un segundo puerto serie por software, en dos pines cualesquiera.  El
bus va ahí, y el USB queda para cargar programas y para `Serial.print()`.  La librería trae
dos sketches listos para eso: `es/PrimerEsclavoRtuSoftSerial` y `es/PrimerMaestroRtuSoftSerial`.

**El precio — leelo antes de cablear.**

- SoftwareSerial solo puede mandar **8N1**: sin paridad, un bit de parada.  Modbus pide 8E1,
  u 8N2 cuando no hay paridad (*MODBUS over Serial Line* V1.02, 2.5.1).  Por eso **todos
  los equipos de ese bus tienen que estar en 8N1**: en el sketch de la otra placa cambiá
  `SERIAL_8E1` por `SERIAL_8N1`.  Un bus con unos equipos en 8E1 y otros en 8N1 no funciona
  de forma confiable.
- Eso hace que el bus **no sea estándar**.  Para aprender entre tus propias placas está
  bien.  Para una instalación real, o para hablar con un equipo que no programaste vos, usá
  un puerto serie de hardware: un ESP32, un STM32 o un Arduino Mega tienen más de uno.
- Velocidad: medido en un Nano hasta 57600 baudios sin errores, y con errores a 115200.
  Quedate en 9600.

**Cableado:** el mismo de A1, pero el módulo va a otros dos pines:

| Módulo | Uno, Nano |
|---|---|
| RO | pin 2 (`MB_RX`) |
| DI | pin 3 (`MB_TX`) |
| DE y RE unidos (solo MAX485) | un pin libre, por ejemplo el 4, escrito en `MB_DE_PIN` de los dos sketches |

Si tu MAX485 trae DE y RE en pines separados, unilos con un cable corto.  Con RE suelto el
receptor queda apagado: el esclavo nunca contesta y la única señal es
`la unidad 1 no contesta` en el maestro.

**Qué cambia en el esclavo.**  La librería de SoftwareSerial:

```cpp
#include <SoftwareSerial.h>        // solo AVR; en otras placas sale antes el #error de arriba
```

Los dos pines del bus son ajustes, así podés usar otros:

```cpp
#ifndef MB_RX
  #define MB_RX 2            // recibe: va a RO del módulo RS-485
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmite: va a DI del módulo RS-485
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: un módulo que prende su transmisor solo;
#endif                       // un MAX485: el pin conectado a DE y RE juntos
```

El puerto ahora es un objeto de tu programa, `bus`, y el esclavo lo recibe junto con la
velocidad (la librería no le puede preguntar a SoftwareSerial a qué velocidad anda):

```cpp
SoftwareSerial bus(MB_RX, MB_TX);                        // el segundo puerto serie, por software
ModbusRtuSlave esclavo(bus, MB_UNIT, MB_BAUD, MB_DE_PIN);
```

En `setup()`, `Serial` es el monitor, y el bus se abre aparte:

```cpp
    bus.begin(MB_BAUD);                  // SoftwareSerial siempre es 8N1
    listo = esclavo.begin(MB_BAUD) && listo;
```

Y como el monitor está libre, el esclavo muestra una vez por segundo lo que el maestro dejó
en sus registros y bobinas — eso es depurar:

```cpp
void mostrar() {
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(registros[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < BOBINA_TOTAL; i++) { Serial.print(' '); Serial.print(bobinas[i]); }
    Serial.println();
}
```

**Qué cambia en el maestro** es lo mismo: `bus`, y el maestro armado con él.

```cpp
ModbusRtuMaster maestro(bus, MB_BAUD, MB_DE_PIN);
```

<details>
<summary>PrimerEsclavoRtuSoftSerial.ino</summary>

<!-- sketch: examples/es/PrimerEsclavoRtuSoftSerial/PrimerEsclavoRtuSoftSerial.ino -->
```cpp
/*
 * PrimerEsclavoRtuSoftSerial -- PrimerEsclavoRtu en un Uno o un Nano, con el bus en otros dos
 * pines para que el cable USB quede libre para cargar programas y para el monitor serie.
 * Versión en inglés: examples/FirstRtuSlaveSoftSerial/
 *
 * Es el esclavo de docs/es/GETTING_STARTED.md, sección A6.  El mapa es el de
 * PrimerEsclavoRtu: registros holding 0..3 y bobinas 0..3.  Además muestra, una vez por
 * segundo, lo que el maestro dejó en ellos, así lo ves desde el monitor serie (115200
 * baudios).
 *
 * EL PRECIO DE SOFTWARESERIAL
 *   SoftwareSerial solo puede mandar 8N1 (sin paridad, un bit de parada).  Modbus pide 8E1, u
 *   8N2 sin paridad (MODBUS over Serial Line V1.02, 2.5.1).  Por eso todos los equipos de
 *   este bus tienen que estar en 8N1: en el sketch de la otra placa, cambiá SERIAL_8E1 por
 *   SERIAL_8N1.  Sirve para aprender entre tus propias placas; para una instalación real usá
 *   un puerto serie de hardware.  Medido en un Nano hasta 57600 baudios; 9600 es lo seguro.
 *
 * AJUSTES DEL USUARIO: MB_UNIT, MB_BAUD, los dos pines del bus y, para un MAX485, MB_DE_PIN.
 */
#include <ModbusEasy.h>
#if !defined(__AVR__)
  #error "Este sketch es para un Uno o un Nano. Las otras placas tienen un segundo puerto de hardware: usa PrimerEsclavoRtu."
#endif
#include <SoftwareSerial.h>        // solo AVR; en otras placas sale antes el #error de arriba

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // dirección de este esclavo en el bus, de 1 a 247, una por equipo
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus; acá 57600 como máximo
#ifndef MB_RX
  #define MB_RX 2            // recibe: va a RO del módulo RS-485
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmite: va a DI del módulo RS-485
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: un módulo que prende su transmisor solo;
#endif                       // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que muestra la bobina 0
// ------------------------------------------------------------------------------------

// El mapa con nombres: cada nombre es la dirección de un registro o de una bobina.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[BOBINA_TOTAL];   // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // otro nombre para registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // otro nombre para registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // la bobina 0, se usa como un bool
bool listo = false;               // true si setup() no encontró nada mal
uint32_t ultimoMostrar = 0;

SoftwareSerial bus(MB_RX, MB_TX);                        // el segundo puerto serie, por software
ModbusRtuSlave esclavo(bus, MB_UNIT, MB_BAUD, MB_DE_PIN);

// La librería la llama después de que el maestro escribió.  Opcional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

// Muestra lo que tienen ahora los registros y las bobinas.
void mostrar() {
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(registros[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < BOBINA_TOTAL; i++) { Serial.print(' '); Serial.print(bobinas[i]); }
    Serial.println();
}

void setup() {
    Serial.begin(115200);                // el USB: monitor serie, no el bus
    Serial.print("esclavo listo, unidad ");
    Serial.println(MB_UNIT);
    pinMode(MB_LED, OUTPUT);

    listo = esclavo.holding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = esclavo.coils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

    bus.begin(MB_BAUD);                  // SoftwareSerial siempre es 8N1
    listo = esclavo.begin(MB_BAUD) && listo;
}

void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    esclavo.task();                                      // contesta al maestro; nada más usa el bus

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED

    if (millis() - ultimoMostrar >= 1000) {              // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

</details>

<details>
<summary>PrimerMaestroRtuSoftSerial.ino</summary>

<!-- sketch: examples/es/PrimerMaestroRtuSoftSerial/PrimerMaestroRtuSoftSerial.ino -->
```cpp
/*
 * PrimerMaestroRtuSoftSerial -- PrimerMaestroRtu en un Uno o un Nano, con el bus en otros dos
 * pines para que el cable USB quede libre para cargar programas y para el monitor serie.
 * Versión en inglés: examples/FirstRtuMasterSoftSerial/
 *
 * Es el maestro de docs/es/GETTING_STARTED.md, sección A6.  Hace las mismas preguntas que
 * PrimerMaestroRtu y muestra el mismo renglón una vez por segundo en el monitor serie (115200
 * baudios).
 *
 * EL PRECIO DE SOFTWARESERIAL
 *   SoftwareSerial solo puede mandar 8N1 (sin paridad, un bit de parada).  Modbus pide 8E1, u
 *   8N2 sin paridad (MODBUS over Serial Line V1.02, 2.5.1).  Por eso todos los equipos de
 *   este bus tienen que estar en 8N1: en el sketch de la otra placa, cambiá SERIAL_8E1 por
 *   SERIAL_8N1.  Sirve para aprender entre tus propias placas; para una instalación real usá
 *   un puerto serie de hardware.  Medido en un Nano hasta 57600 baudios; 9600 es lo seguro.
 *
 * AJUSTES DEL USUARIO: MB_UNIT, MB_BAUD, los dos pines del bus y, para un MAX485, MB_DE_PIN.
 */
#include <ModbusEasy.h>
#if !defined(__AVR__)
  #error "Este sketch es para un Uno o un Nano. Las otras placas tienen un segundo puerto de hardware: usa PrimerMaestroRtu."
#endif
#include <SoftwareSerial.h>        // solo AVR; en otras placas sale antes el #error de arriba

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1          // el esclavo al que se le pregunta; PrimerEsclavoRtu usa 1
#endif
#define MB_BAUD 9600         // la misma en todos los equipos del bus; acá 57600 como máximo
#ifndef MB_RX
  #define MB_RX 2            // recibe: va a RO del módulo RS-485
#endif
#ifndef MB_TX
  #define MB_TX 3            // transmite: va a DI del módulo RS-485
#endif
#ifndef MB_DE_PIN
  #define MB_DE_PIN -1       // -1: un módulo que prende su transmisor solo;
#endif                       // un MAX485: el pin conectado a DE y RE juntos
#define MB_LED LED_BUILTIN   // el LED que queda prendido mientras el esclavo contesta
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas
// ------------------------------------------------------------------------------------

// El mapa del esclavo con nombres: los mismos que en el sketch del esclavo.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // acá llegan los registros holding 0..3 del esclavo
bool bobinasLeidas[4];       // acá llegan las bobinas 0..3 del esclavo
uint16_t aEscribir[2];       // estos dos van a los registros holding 2 y 3
uint16_t& valor     = aEscribir[0];   // va a REG_VALOR (registro holding 2)
uint16_t& otroValor = aEscribir[1];   // va a REG_OTRO_VALOR (registro holding 3)
bool bobinasAEscribir[4];    // estas cuatro van a las bobinas 0..3
bool listo = false;          // true si setup() no encontró nada mal

int8_t lineaLeer = -1;       // las cuatro "líneas" de la tabla, una por pregunta
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;

SoftwareSerial bus(MB_RX, MB_TX);                        // el segundo puerto serie, por software
ModbusRtuMaster maestro(bus, MB_BAUD, MB_DE_PIN);

// Muestra un renglón con todo lo que el maestro sabe del esclavo.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.print("la unidad ");
        Serial.print(MB_UNIT);
        Serial.println(" no contesta");
        return;
    }
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   escrituras aceptadas: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "si" : "no");
}

void setup() {
    Serial.begin(115200);                // el USB: monitor serie, no el bus
    pinMode(MB_LED, OUTPUT);

    bus.begin(MB_BAUD);                  // SoftwareSerial siempre es 8N1
    listo = maestro.begin(MB_BAUD);

    // Se describen las preguntas una vez.  Acá no sale nada: task() las manda, de a una.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = listo && lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;
}

void loop() {
    if (!listo) {                                        // algo falló en setup():
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver A5)
        return;
    }

    maestro.task();                                      // el único lugar que usa el bus

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // va al registro holding 2
    otroValor = 1234;                                    // va al registro holding 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // bobina 0: parpadea el LED del esclavo
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // prendido mientras contesta

    if (millis() - ultimoMostrar >= MB_PERIODO) {        // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

</details>

**Probarlo.**  Dos armados comunes:

- *Esclavo en un Nano con SoftwareSerial, maestro en un ESP32 con `es/PrimerMaestroRtu`:* en
  el maestro cambiá `SERIAL_8E1` por `SERIAL_8N1`.  El monitor del maestro muestra el renglón
  de A4.
- *Los dos en Unos o Nanos:* `es/PrimerEsclavoRtuSoftSerial` en uno y
  `es/PrimerMaestroRtuSoftSerial` en el otro; los dos ya están en 8N1.

El monitor del esclavo, a 115200 baudios, muestra primero `esclavo listo, unidad 1` y
después, una vez por segundo, algo como:

```
registros: 37 36 37 1234   bobinas: 1 1 0 1
```

Los registros 2 y 3 y las bobinas son lo que escribió el maestro; los registros 0 y 1 son
del esclavo.  Si el maestro dice `la unidad 1 no contesta`, revisá A5, que **todos** los
equipos del bus estén en 8N1 y, con un MAX485, que DE y RE estén unidos.

## A7. Hacerlo tuyo

- **Más registros:** agregá un nombre al `enum` antes de `REG_TOTAL`, por ejemplo
  `REG_TEMPERATURA`.  El arreglo y `holding()` crecen solos, porque usan `REG_TOTAL`.  En el
  maestro agregá el mismo nombre en el mismo lugar.
- **Registros que no están seguidos (lectura y escritura):** Modbus lee y escribe rangos
  seguidos: una dirección inicial y una cantidad (MODBUS Application Protocol V1.1b3, 6.3 y
  6.12).  Si el rango incluye una dirección que el equipo no tiene, contesta error (excepción
  02).  Para registros separados (tensión en el 0, corriente en el 6, consigna en el 12…),
  una línea por registro:

  ```cpp
  uint16_t tension = 0, corriente = 0;   // registros 0 y 6 del equipo: se leen
  uint16_t consigna = 0, modo = 0;       // registros 12 y 30 del equipo: se escriben
  int8_t lineaTension = -1, lineaCorriente = -1, lineaConsigna = -1, lineaModo = -1;

  // en setup():
  lineaTension   = maestro.readHolding(MB_UNIT, 0, 1, &tension, 1000);     // cada segundo
  lineaCorriente = maestro.readHolding(MB_UNIT, 6, 1, &corriente, 1000);
  lineaConsigna  = maestro.writeHolding(MB_UNIT, 12, 1, &consigna, 0);     // 0: a pedido
  lineaModo      = maestro.writeHolding(MB_UNIT, 30, 1, &modo, 0);

  // en loop(), cuando cambia lo que querés mandar:
  consigna = 500;
  maestro.request(lineaConsigna);   // pending(lineaConsigna) es true hasta que contesten
  ```

  - `&tension` es la dirección de la variable: funciona como un arreglo de uno.
  - Registros seguidos (por ejemplo 40 y 41) van juntos en una línea, con un arreglo de dos.
  - Este ejemplo usa las 4 líneas de la tabla: es un sketch aparte, no algo para sumarle al
    maestro de esta guía.  Para más líneas, `MODBUS_EASY_POLLS` como opción de compilación
    (`build_flags`), no como `#define` en el sketch ([AVR.md](AVR.md)).
  - Una sola escritura sin usar la tabla: `maestro.client().writeSingle(MB_UNIT, 12, 500)`
    (función 06).  Devuelve `false` si el bus está ocupado: probá en la vuelta siguiente.  Ver
    [API.md](API.md).
- **Otros tipos de datos:** `esclavo.inputs()` para registros de entrada (el maestro solo
  puede leerlos) y `esclavo.discretes()` para entradas discretas (bits que el maestro solo
  puede leer).
- **Ejemplos siguientes:** `es/EsclavoLeerEscribir` y `es/MaestroLeerEscribir` hacen lo
  mismo con entradas y salidas reales, dos esclavos y un pulsador;
  [FUNCTION_CODES.md](FUNCTION_CODES.md) explica cada función de Modbus, con los bytes que
  viajan.

---

# Parte B — Modbus TCP por WiFi

## B1. Qué cambia

- **Sin cables.**  Las dos placas se conectan a la misma red WiFi.
- **Una dirección IP en lugar de una unidad.**  El maestro abre una conexión a la dirección IP
  del esclavo, puerto **502**, el puerto de Modbus TCP.  El número de unidad sigue viajando;
  cuando el maestro le habla directo al equipo la especificación recomienda 255, y el esclavo
  de esta guía contesta a cualquiera.
- **El WiFi tarda unos segundos en conectar.**  Los sketches no lo esperan en `setup()`:
  `loop()` vuelve enseguida hasta que está arriba, así nada se traba.

## B2. El esclavo

El mapa, los arreglos, la función opcional y las dos líneas de tu programa son los de la parte
A.  Lo que cambia es el principio: tu red WiFi, y tres objetos en lugar de uno — el puerto que
escucha en el 502, el mapa (`RegisterBank`, con un bloque por tipo de dato) y el esclavo.  La
unidad `0` hace que conteste a cualquier número de unidad.

```cpp
// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // tu red; nunca publiques la real
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // el puerto de Modbus TCP
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------
```

```cpp
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // un bloque por área: registros y bobinas
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: contesta a cualquier número de unidad
```

En `setup()` los arreglos van al mapa con `addHolding()` y `addCoils()`, y el WiFi arranca sin
esperar:

```cpp
void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}
```

En `loop()` no pasa nada hasta que el WiFi está arriba.  La primera vez que lo está, el
esclavo empieza a escuchar y **muestra su dirección IP**: anotala, el maestro la necesita.
Como en la parte A, `listo` guarda si todo arrancó, y si no el LED parpadea rápido.

```cpp
void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que atender
    if (!arrancado) {                                    // primera vuelta con WiFi: arranca una vez
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("esclavo listo en ");
        Serial.print(WiFi.localIP());
        Serial.print(", puerto ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    esclavo.task();                                      // contesta al maestro

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED
}
```

Nunca publiques un sketch con el nombre y la clave reales de tu red adentro.

<details>
<summary>PrimerEsclavoTcp.ino</summary>

<!-- sketch: examples/es/PrimerEsclavoTcp/PrimerEsclavoTcp.ino -->
```cpp
/*
 * PrimerEsclavoTcp -- el mismo esclavo que PrimerEsclavoRtu, por WiFi (Modbus TCP).
 * Versión en inglés: examples/FirstTcpSlave/
 *
 * Es el esclavo de docs/es/GETTING_STARTED.md, parte B.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerMaestroTcp/, en otra placa de la misma red WiFi.
 * Placas: familia ESP32 y ESP8266.
 *
 * EL MAPA (el mismo de PrimerEsclavoRtu)
 *   registro holding 0   segundos desde que arrancó la placa   lo escribe esta placa
 *   registro holding 1   cuántas veces un maestro escribió      lo escribe esta placa
 *                        registros
 *   registro holding 2   un valor que escribe el maestro        lo escribe el maestro
 *   registro holding 3   otro valor que escribe el maestro      lo escribe el maestro
 *   bobina 0             el LED de la placa                     la escribe el maestro
 *   bobinas 1 a 3        libres; las escribe el maestro         las escribe el maestro
 *
 * Cuando el WiFi está arriba muestra su dirección en la consola USB (115200 baudios):
 *     esclavo listo en 192.168.1.50, puerto 502
 * Esa dirección va en el maestro.
 *
 * AJUSTES DEL USUARIO: la red WiFi y su clave.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // tu red; nunca publiques la real
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // el puerto de Modbus TCP
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

// El mapa con nombres: cada nombre es la dirección de un registro o de una bobina.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[BOBINA_TOTAL];   // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // otro nombre para registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // otro nombre para registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // la bobina 0, se usa como un bool
bool listo = false;               // true si al arrancar no hubo nada mal

// Tres objetos en lugar del único del esclavo RTU: el puerto, el mapa y el esclavo.
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // un bloque por área: registros y bobinas
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: contesta a cualquier número de unidad

bool arrancado = false;      // el esclavo empieza a escuchar cuando el WiFi está arriba

// La librería la llama después de que un maestro escribió.  Opcional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que atender
    if (!arrancado) {                                    // primera vuelta con WiFi: arranca una vez
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("esclavo listo en ");
        Serial.print(WiFi.localIP());
        Serial.print(", puerto ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    esclavo.task();                                      // contesta al maestro

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED
}
```

</details>

Cargalo, abrí el monitor serie a 115200 baudios y esperá el renglón
`esclavo listo en …, puerto 502`.

## B3. El maestro

Los arreglos, las cuatro líneas de la tabla y los valores que escribe son los de la parte A.
En los ajustes, además de la red, escribí **la dirección que mostró el esclavo** en
`SLAVE_IP`, con comas en lugar de puntos:

```cpp
// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // la misma red que el esclavo
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // la dirección que mostró el esclavo
#endif
#define TCP_PORT 502         // el puerto de Modbus TCP
#define MB_UNIT 255          // por TCP directo al equipo, 255 (el esclavo contesta a cualquiera)
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas
#define REINTENTO_MS 2000    // milisegundos entre dos intentos de conexión
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------
```

Tres objetos: la conexión TCP, el cliente que espera cada respuesta (1000 ms como máximo) y la
tabla de preguntas:

```cpp
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms de espera para cada respuesta
modbus::PollTable maestro(cliente);
```

En `loop()` lo nuevo es la conexión: cuando está caída, el maestro vuelve a intentar cada dos
segundos, no en cada vuelta, porque un intento puede tardar segundos.  El resto es el `loop()`
de la parte A.

```cpp
void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que preguntar
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // no en cada vuelta: puede tardar segundos
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    maestro.task();                                      // manda las preguntas, de a una

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // va al registro holding 2
    otroValor = 1234;                                    // va al registro holding 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // bobina 0: parpadea el LED del esclavo
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // prendido mientras contesta
    if (millis() - ultimoMostrar >= MB_PERIODO) {        // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

<details>
<summary>PrimerMaestroTcp.ino</summary>

<!-- sketch: examples/es/PrimerMaestroTcp/PrimerMaestroTcp.ino -->
```cpp
/*
 * PrimerMaestroTcp -- el mismo maestro que PrimerMaestroRtu, por WiFi (Modbus TCP).
 * Versión en inglés: examples/FirstTcpMaster/
 *
 * Es el maestro de docs/es/GETTING_STARTED.md, parte B.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerEsclavoTcp/, en otra placa de la misma red WiFi.
 * Placas: familia ESP32 y ESP8266.
 *
 * QUÉ HACE, UNA VEZ POR SEGUNDO
 *   lee       los registros holding 0..3 del esclavo
 *   lee       las bobinas 0..3 del esclavo
 *   escribe   los registros holding 2..3: sus propios segundos y el número 1234
 *   escribe   las bobinas 0..3: la bobina 0 cambia cada segundo, así parpadea el LED del
 *             esclavo
 * Muestra lo leído en la consola USB (115200 baudios).  Si se corta la conexión, vuelve a
 * intentar cada dos segundos.
 *
 * AJUSTES DEL USUARIO: la red WiFi y su clave, y la dirección que mostró el esclavo.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // la misma red que el esclavo
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // la dirección que mostró el esclavo
#endif
#define TCP_PORT 502         // el puerto de Modbus TCP
#define MB_UNIT 255          // por TCP directo al equipo, 255 (el esclavo contesta a cualquiera)
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas
#define REINTENTO_MS 2000    // milisegundos entre dos intentos de conexión
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

// El mapa del esclavo con nombres: los mismos que en el sketch del esclavo.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // acá llegan los registros holding 0..3 del esclavo
bool bobinasLeidas[4];       // acá llegan las bobinas 0..3 del esclavo
uint16_t aEscribir[2];       // estos dos van a los registros holding 2 y 3
uint16_t& valor     = aEscribir[0];   // va a REG_VALOR (registro holding 2)
uint16_t& otroValor = aEscribir[1];   // va a REG_OTRO_VALOR (registro holding 3)
bool bobinasAEscribir[4];    // estas cuatro van a las bobinas 0..3
bool listo = false;          // true si al arrancar no hubo nada mal

int8_t lineaLeer = -1;       // las cuatro "líneas" de la tabla, una por pregunta
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;
uint32_t ultimoIntento = 0;
bool arrancado = false;      // el maestro arranca cuando el WiFi está arriba

// Tres objetos en lugar del único del maestro RTU: la conexión, el cliente y la tabla
// de preguntas.
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms de espera para cada respuesta
modbus::PollTable maestro(cliente);

// Muestra un renglón con todo lo que el maestro sabe del esclavo.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.println(puerto.connected() ? "el esclavo no contesta" : "sin conexion");
        return;
    }
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   escrituras aceptadas: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "si" : "no");
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    // Se describen las preguntas una vez.  Acá no sale nada: task() las manda, de a una.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que preguntar
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // no en cada vuelta: puede tardar segundos
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    maestro.task();                                      // manda las preguntas, de a una

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    valor = segundos;                                    // va al registro holding 2
    otroValor = 1234;                                    // va al registro holding 3
    bobinasAEscribir[0] = (segundos % 2) == 0;           // bobina 0: parpadea el LED del esclavo
    bobinasAEscribir[1] = true;
    bobinasAEscribir[2] = false;
    bobinasAEscribir[3] = true;

    digitalWrite(MB_LED, maestro.ok(lineaLeer) ? HIGH : LOW);   // prendido mientras contesta
    if (millis() - ultimoMostrar >= MB_PERIODO) {        // una vez por segundo, sin delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
```

</details>

## B4. Probarlo

Con el esclavo andando, cargá el maestro y abrí su monitor serie a 115200 baudios.  Aparece el
mismo renglón que en la parte A, una vez por segundo:

```
registros: 41 40 41 1234   bobinas: 1 1 0 1   escrituras aceptadas: si
```

y el LED del esclavo cambia cada segundo.  Mientras se conecta, los primeros
renglones pueden decir `sin conexion`, `el esclavo no contesta` o `escrituras aceptadas: no`;
a los pocos segundos todos dicen `si`.

## B5. Si no funciona

| Ves | Revisá |
|---|---|
| un LED parpadea rápido, varias veces por segundo | Algo falló al arrancar: ver el mismo renglón en A5. |
| el esclavo nunca muestra su dirección | Nombre y clave de la red; la red tiene que ser de 2,4 GHz. |
| `sin conexion` | `SLAVE_IP` es la dirección que mostró el esclavo, con comas; las dos placas en la misma red.  Las redes de invitados suelen prohibir que un equipo llegue a otro. |
| `el esclavo no contesta` | El esclavo se reinició y recibió otra dirección: mirá de nuevo su consola. |
| las lecturas andan, `escrituras aceptadas: no` | El maestro escribe una dirección que el esclavo no tiene. |

## B6. Preguntarle al esclavo desde una computadora (opcional)

Cualquier programa maestro de Modbus puede hablar con estos esclavos.  Con
[mbpoll](https://github.com/epsilonrt/mbpoll), por ejemplo, `-0` quiere decir "las
direcciones empiezan en 0", `-t 4` registros holding, `-t 0` bobinas:

```
mbpoll -m tcp -a 255 -0 -t 4 -r 0 -c 4 -1 192.168.1.50                       # esclavo TCP
mbpoll -m rtu -a 1 -b 9600 -P even -0 -t 4 -r 0 -c 4 -1 /dev/ttyUSB0       # esclavo RTU, con un adaptador USB a RS-485
mbpoll -m tcp -a 255 -0 -t 0 -r 0 -1 192.168.1.50 1                          # escribir 1 en la bobina 0
```

En Windows el puerto no es `/dev/ttyUSB0` sino `COM3` o el que muestre el Administrador de
dispositivos.  En un bus RS-485 tiene que haber un solo maestro: desconectá la placa maestra
mientras pregunta la computadora.
