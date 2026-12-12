/*
 * EsclavoLeerEscribir -- un esclavo RTU cuyos registros son variables normales.
 * Versión en inglés: examples/SlaveReadWrite/
 *
 * QUÉ HACE
 *   Publica una medición para que el maestro la lea, usa una consigna que el
 *   maestro escribe, refleja una bobina en una salida y una entrada digital en
 *   una entrada discreta, y cuenta las escrituras que hace el maestro. Nada más.
 *
 * VOCABULARIO
 *   esclavo = servidor: tiene los registros y responde cuando le preguntan.
 *   maestro = cliente: pregunta.  Este sketch es el esclavo.
 *
 * LA ÚNICA IDEA
 *   No hay ninguna llamada para "escribir un registro" ni para "leer un
 *   registro".  El registro ES una variable de este programa.  `registros[0]` y
 *   `temperatura` son dos nombres para los mismos dos bytes de RAM:
 *
 *       uint16_t registros[4];                    // el almacenamiento
 *       uint16_t& temperatura = registros[0];     // otro nombre para registros[0]
 *       esclavo.holding(0, registros, 4);         // le entrega a la librería la DIRECCIÓN
 *
 *   `holding()` no copia nada: la librería guarda el puntero y, cuando el maestro
 *   pregunta, lee lo que haya en esos bytes en ese momento.  Así que asignar a la
 *   variable es publicar, y usar la variable es consumir lo que escribió el
 *   maestro.  En el medio no hay nada.
 *
 * DÓNDE OCURRE EL TRÁFICO
 *   Todo lo que viaja por el cable ocurre dentro de task().  Nada más en este
 *   sketch toca el puerto, y un esclavo NUNCA envía por su cuenta: sólo responde
 *   al maestro que está preguntando en ese momento.
 *
 * QUIÉN CAMBIA UN VALOR, CÓMO SE ENTERA EL OTRO, CUÁNTO TARDA
 *   | quién lo cambia        | cómo se entera el otro        | cuánto tarda        |
 *   |------------------------|-------------------------------|---------------------|
 *   | este esclavo cambia    | el maestro lo lee en su       | hasta un período    |
 *   | una variable suya     | próximo sondeo                | de lectura          |
 *   | el maestro, línea con  | esta variable cambia sola     | hasta un período    |
 *   | período                | dentro de task()              | de escritura        |
 *   | el maestro, a pedido   | lo mismo, al llamar request() | una transacción     |
 *   | un SCADA escribe acá   | esta variable cambia sola y   | una transacción     |
 *   | (igual que el anterior)| onWrite() te avisa            |                     |
 *
 * RESPUESTAS A LAS CUATRO PREGUNTAS
 *   1. "No veo dónde se pasa el valor de la variable al registro."
 *      No hay ningún paso.  `temperatura` ES `registros[0]`.  Mirá las dos
 *      líneas marcadas WRITE abajo: la primera asigna por el apodo, la segunda
 *      escribe `registros[REG_SEGUNDOS]` sin apodo alguno, porque ese registro
 *      a propósito no lo tiene.  Las dos son la misma clase de sentencia.
 *   2. "¿Cómo sabe la librería que cambié un valor y tiene que enviarlo?"
 *      Como esclavo no lo sabe ni lo necesita.  Un esclavo no envía nunca nada
 *      por su cuenta.  Cuando el maestro pregunta, task() responde con el valor
 *      que haya en la variable en ese instante.
 *   3. "¿Y si el esclavo cambia un valor?"
 *      El maestro se entera en su próxima lectura, con un retraso máximo de un
 *      período de sondeo.  Este sketch es el esclavo, así que eso le toca al
 *      otro lado; MasterReadWrite lo muestra.
 *   4. "¿Y si el maestro cambia un valor?"
 *      La variable cambia sola dentro de task().  Se lee como cualquier otra
 *      variable, y onWrite() te avisa en el momento, sin comparar nada.
 *
 * CABLEADO (mínimo)
 *   Módulo RS-485: RO -> RX de Serial, DI -> TX de Serial, VCC, GND, y A/B al
 *   bus con los demás nodos, 120 ohmios en los dos extremos.
 *   En un Nano con el módulo en D0/D1 el cable USB tiene que estar afuera
 *   mientras se usa el bus: D0 está compartido entre el módulo y el puente USB.
 *   Una placa de 5 V no alimenta directamente una de 3,3 V; entre ellas van los
 *   transceptores RS-485, no cables.
 *
 * AJUSTES DEL USUARIO
 */
#include <ModbusEasy.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // algunos núcleos no nombran el LED de la placa (ESP32 Dev Module: GPIO2)
#endif

// El puerto al que está cableado el módulo RS-485.  "Serial" sólo es el bus donde la
// consola y el bus no son el mismo periférico, y eso no se cumple en todas las placas:
//   Uno / Nano   Serial  = D0/D1      (el cable USB tiene que estar afuera mientras se usa el bus)
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 = un UART libre (la consola USB sigue funcionando)
//   STM32        Serial1 = PA10/PA9 en una Black Pill (también es "Serial" si no hay USB CDC)
#if defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#elif defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD; un ESP32 necesita los pines en begin()
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#else
  #define MB_SERIAL Serial
#endif


#ifndef MB_UNIT
  #define MB_UNIT 1        // dirección de este esclavo en el bus; se puede sobrescribir al compilar
#endif
#define MB_BAUD 9600
#define PIN_RELE 12        // la bobina 0 mueve esta salida
#define PIN_ENTRADA 4      // la entrada digital 0 pasa a la entrada discreta 0

// Un nombre por registro.  El primer nombre de cada área es la dirección 0.
enum : uint16_t { REG_TEMPERATURA, REG_CONSIGNA, REG_SEGUNDOS, REG_ESCRITURAS, REG_COUNT };
enum : uint16_t { COIL_RELE, COIL_COUNT };
enum : uint16_t { DI_ENTRADA, DI_COUNT };

// El almacenamiento.  Estos arreglos son del sketch; la librería sólo guarda su dirección.
uint16_t registros[REG_COUNT];
uint16_t bobinas[COIL_COUNT];
uint16_t entradas[DI_COUNT];

// Otro nombre para la misma memoria.  Sin copia, sin setter, sin getter.
uint16_t& temperatura = registros[REG_TEMPERATURA];
uint16_t& consigna    = registros[REG_CONSIGNA];
// registros[REG_SEGUNDOS] y registros[REG_ESCRITURAS] no tienen apodo a propósito:
// escribirlos directamente es exactamente la misma clase de sentencia.

modbus::Coil rele(bobinas[COIL_RELE]);       // se comporta como un bool, misma memoria

ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT);

// Opcional: te avisa que el maestro escribió, sin comparar valores.
// Cuando esto corre, la escritura ya está aplicada.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t count) {
    if (area == modbus::Area::Holding) {
        registros[REG_ESCRITURAS] = static_cast<uint16_t>(registros[REG_ESCRITURAS] + count);
    }
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);   // la línea READ de abajo mueve este LED
    pinMode(PIN_RELE, OUTPUT);
    pinMode(PIN_ENTRADA, INPUT_PULLUP);

    // Entregar los arreglos.  Este es el único enlace entre ellos y Modbus:
    // la librería guarda estos punteros, no copia los valores.
    esclavo.holding(0, registros, REG_COUNT);
    esclavo.coils(0, bobinas, COIL_COUNT);
    esclavo.discretes(0, entradas, DI_COUNT);
    esclavo.onWrite(alEscribir);          // opcional: borrá estas dos líneas para quitarlo

#if defined(ESP32)
    esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    esclavo.begin(MB_BAUD, SERIAL_8E1);
#endif
}

void loop() {
    esclavo.task();                                              // acá ocurre todo el tráfico

    temperatura = static_cast<uint16_t>(analogRead(A0));         // WRITE: publica una medición
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: lo mismo, sin apodo

    digitalWrite(LED_BUILTIN, consigna > 500);                   // READ: usa lo que escribió el maestro
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                   // READ: bobina que escribió el maestro
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;     // entrada digital a entrada discreta
}
