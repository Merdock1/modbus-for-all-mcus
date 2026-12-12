/*
 * MaestroLeerEscribirNucleo -- el mismo maestro que MaestroLeerEscribir, con la librería
 * principal.  Versión en inglés: examples/MasterReadWriteCore/
 *
 * Par: examples/es/MaestroLeerEscribir/ (capa fácil, ModbusEasy.h).  Los dos sketches hacen
 * el mismo programa; sólo cambian las declaraciones y setup().  Leé primero aquél: explica
 * que las líneas se declaran una vez en setup(), y responde las cuatro preguntas sobre
 * quién cambia un valor y cuándo se entera este lado.
 *
 * CUÁL CONVIENE
 *   Capa fácil (ModbusEasy.h): para empezar, y para RTU.  Hay menos que declarar.
 *   Éste (modbus/Modbus.h): cuando hace falta TCP, ASCII, una pasarela, el pin de
 *     habilitación de recepción, varios bancos, o cualquier control que el envoltorio no
 *     expone.
 *
 * QUÉ CAMBIA
 *   La capa fácil arma el puerto, el cliente y la tabla dentro de ModbusRtuMaster.
 *   Acá se declaran explícitamente, y la tabla sigue siendo lo que maneja loop() -- por
 *   eso loop() no cambia nada.
 *
 * VOCABULARIO
 *   maestro = cliente: pregunta.  esclavo = servidor: responde.  Este sketch es el maestro.
 *
 * LAS LÍNEAS SE DECLARAN UNA VEZ, EN setup()
 *   readHolding() y writeHolding() no envían nada.  Agregan una línea a una tabla y le
 *   entregan la dirección de la variable que tiene el valor:
 *
 *       lineaLeer = readHolding(2, 0, 2, leidosA, 500);      // cada 500 ms
 *       lineaPedir = writeHolding(4, 1, 1, &consigna, 0);    // 0: sólo cuando se pide
 *
 *   task() hace el trabajo.  En loop() lo único que queda es usar variables.
 *
 * DÓNDE OCURRE EL TRÁFICO
 *   Todo ocurre dentro de task().  Hay un intercambio en vuelo por vez, y un request()
 *   durante un intercambio queda en cola para el próximo turno de esa línea, no se manda
 *   encima del que está.
 *
 * QUIÉN CAMBIA UN VALOR, CÓMO SE ENTERA EL OTRO, CUÁNTO TARDA
 *   | quién lo cambia        | cómo se entera este lado       | cuánto tarda        |
 *   |------------------------|--------------------------------|---------------------|
 *   | el esclavo, por su     | la próxima lectura de esa      | hasta su período    |
 *   | cuenta                 | línea                          |                     |
 *   | este maestro, una línea| el esclavo responde la         | una transacción     |
 *   | de escritura           | escritura; la lectura siguiente|                     |
 *   |                        | lo muestra                     |                     |
 *   | un SCADA, por TCP      | igual que la primera fila      | hasta su período    |
 *
 * RESPUESTAS A LAS CUATRO PREGUNTAS
 *   1. "No veo dónde se pasa el valor de la variable al registro."
 *      No hay ningún paso.  El arreglo se entrega una sola vez a la tabla y task() escribe
 *      cada respuesta directamente ahí.  `leidosA[0]` es un registro de la unidad 2.
 *   2. "¿Cómo sabe la librería que cambié un valor y tiene que enviarlo?"
 *      No vigila nada.  Con período, la tabla sigue preguntando sola; con 0, llamás a
 *      request() para un intercambio.  Sin task() no sale nada nunca.
 *   3. "¿Y si el esclavo cambia un valor?"
 *      Se ve en la próxima lectura de esa línea, o sea después de un período como máximo.
 *      Modbus no tiene notificación.
 *   4. "¿Y si el maestro cambia un valor?"
 *      writeHolding() anota una línea de escritura.  No la des por buena hasta que ok()
 *      diga que el esclavo la aceptó; mientras tanto el esclavo conserva el valor viejo.
 *
 * CABLEADO (mínimo)
 *   Módulo RS-485: RO -> RX, DI -> TX, VCC, GND, y A/B al bus con los demás nodos,
 *   120 ohmios en los dos extremos.  Una placa de 5 V no alimenta directamente una de 3,3 V.
 *
 * AJUSTES DEL USUARIO
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // algunos núcleos no nombran el LED de la placa (ESP32 Dev Module: GPIO2)
#endif

#define MB_BAUD 9600
#define MB_TIMEOUT 1000    // milisegundos antes de dar por perdida una pregunta
#define MB_PERIODO 500     // milisegundos entre lecturas, y entre latidos
#define PIN_BOTON 7        // a masa; cada pulsación cambia la consigna
#ifndef MB_ESCLAVO_A
  #define MB_ESCLAVO_A 2   // se puede sobrescribir al compilar, para un banco con otras unidades
#endif
#ifndef MB_ESCLAVO_B
  #define MB_ESCLAVO_B 4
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
    #define MB_RX 18         // GPIO18 = U1RXD
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#else
  #define MB_SERIAL Serial
#endif
// La consola sólo sirve donde no es el mismo puerto que el bus.  En Uno, Nano y ESP8266 el
// bus ES Serial, así que imprimir mandaría texto al par RS-485 y rompería las tramas; en
// esas placas el resultado se ve en LED_BUILTIN (en algunas placas ese LED está activo
// en bajo, así que ahí se enciende cuando la lectura FALLA; igual es señal de vida).
// En ESP32 el bus es Serial1 y la consola sigue funcionando; en STM32 sólo si la placa
// tiene activado el USB CDC, porque si no Serial ES Serial1.
#if defined(ESP32) || (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define MB_CONSOLE Serial
#else
  struct NoConsole {                     // sin consola: Serial ya es el bus
      void begin(unsigned long) {}
      void print(const char*) {}
      void print(uint16_t) {}
      void println(uint16_t) {}
      void println(const char*) {}
  };
  static NoConsole MB_CONSOLE;
#endif


modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client cliente(puerto, millis, MB_TIMEOUT);
modbus::PollTable maestro(cliente, millis);   // la tabla que maneja loop()

// Un arreglo por esclavo.  Acá caen las respuestas; no es una copia de una copia.
uint16_t leidosA[2];
uint16_t leidosB[2];
uint16_t consigna = 0;                        // el valor que manda la línea de escritura
uint16_t latido = 0;                          // el latido que manda la línea de escritura
int8_t lineaLeer = -1;
int8_t lineaLeerB = -1;
int8_t lineaPedir = -1;                       // escritura, sólo cuando request() lo pide
int8_t lineaLatido = -1;                      // escritura, cada período
uint16_t antesA = 0;
uint16_t antesB = 0;
bool antesPulsado = false;
bool antesEnFallo = false;

void setup() {
    MB_CONSOLE.begin(115200);
    pinMode(LED_BUILTIN, OUTPUT);   // el resultado, en placas sin consola
    pinMode(PIN_BOTON, INPUT_PULLUP);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    puerto.begin();

    // Anotar las líneas.  Acá no se envía ninguna trama: sólo se arma la tabla.
    lineaLeer   = maestro.readHolding(MB_ESCLAVO_A, 0, 2, leidosA, MB_PERIODO);
    lineaLeerB  = maestro.readHolding(MB_ESCLAVO_B, 0, 2, leidosB, MB_PERIODO);
    lineaPedir  = maestro.writeHolding(MB_ESCLAVO_B, 1, 1, &consigna, 0);
    lineaLatido = maestro.writeHolding(MB_ESCLAVO_A, 3, 1, &latido, MB_PERIODO);
}

void loop() {
    maestro.task();                                        // acá y sólo acá se usa el bus

    const bool pulsado = digitalRead(PIN_BOTON) == LOW;     // una pulsación cambia la consigna
    if (pulsado && !antesPulsado) {
        consigna = static_cast<uint16_t>(consigna + 10);
        maestro.request(lineaPedir);                       // WRITE: sólo ahora, y una vez
    }
    antesPulsado = pulsado;

    latido = static_cast<uint16_t>(millis() / 1000);       // WRITE: se manda cada MB_PERIODO

    digitalWrite(LED_BUILTIN, maestro.ok(lineaLeer));      // el resultado, donde no hay consola

    if (maestro.ok(lineaLeer) && leidosA[0] != antesA) {    // READ: imprimir cuando cambia
        antesA = leidosA[0];
        MB_CONSOLE.print("A ");
        MB_CONSOLE.println(antesA);
    }
    if (maestro.ok(lineaLeerB) && leidosB[1] != antesB) {   // READ: el registro que se mueve
        antesB = leidosB[1];
        MB_CONSOLE.print("B ");
        MB_CONSOLE.println(antesB);
    }
    const bool enFallo = maestro.fails(lineaLeerB) > 2;     // imprimir una vez al cambiar de estado
    if (enFallo != antesEnFallo) {
        antesEnFallo = enFallo;
        MB_CONSOLE.println(enFallo ? "la unidad B no contesta" : "la unidad B volvió");
    }
}
