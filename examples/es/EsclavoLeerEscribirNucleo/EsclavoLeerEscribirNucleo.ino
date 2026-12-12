/*
 * EsclavoLeerEscribirNucleo -- el mismo esclavo que EsclavoLeerEscribir, con la librería
 * principal.  Versión en inglés: examples/SlaveReadWriteCore/
 *
 * Par: examples/es/EsclavoLeerEscribir/ (capa fácil, ModbusEasy.h).  Los dos sketches
 * hacen el mismo programa; sólo cambian las declaraciones y setup().  Leé primero aquél:
 * explica la idea de que el registro ES una variable del programa, y responde las cuatro
 * preguntas sobre quién cambia un valor y cuándo se entera el otro lado.
 *
 * CUÁL CONVIENE
 *   Capa fácil (ModbusEasy.h): para empezar, y para RTU.  Hay menos que declarar y el
 *     objeto lleva adentro el puerto, el banco y el servidor.
 *   Éste (modbus/Modbus.h): cuando hace falta TCP, ASCII, una pasarela, el pin de
 *     habilitación de recepción de un MAX485, varios bancos de registros, o cualquier
 *     control que el envoltorio no expone.  Es el mismo motor con menos capas encima.
 *
 * QUÉ CAMBIA
 *   La capa fácil arma el banco y el servidor dentro de ModbusRtuSlave.
 *   Acá se declaran explícitamente: un puerto, un banco con sus bloques y un servidor.
 *   loop() no cambia nada -- eso es justamente lo que muestra el ejemplo.
 *
 * VOCABULARIO
 *   esclavo = servidor: tiene los registros y responde cuando le preguntan.
 *   maestro = cliente: pregunta.  Este sketch es el esclavo.
 *
 * DÓNDE OCURRE EL TRÁFICO
 *   Todo lo que viaja por el cable ocurre dentro de task().  Un esclavo no envía nunca
 *   por su cuenta: responde al maestro que está preguntando en ese momento.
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
 * CABLEADO (mínimo)
 *   Módulo RS-485: RO -> RX de Serial, DI -> TX de Serial, VCC, GND, y A/B al bus con
 *   los demás nodos, 120 ohmios en los dos extremos.  En un Nano con el módulo en D0/D1
 *   el cable USB tiene que estar afuera mientras se usa el bus.  Una placa de 5 V no
 *   alimenta directamente una de 3,3 V; entre ellas van los transceptores RS-485.
 *
 * AJUSTES DEL USUARIO
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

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

// Las tres piezas que la capa fácil esconde.
modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::RegisterBank::Block bloques[3];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, MB_UNIT);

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

    // Entregar los arreglos, un bloque por área.
    banco.addHolding(0, registros, REG_COUNT);
    banco.addCoils(0, bobinas, COIL_COUNT);
    banco.addDiscretes(0, entradas, DI_COUNT);
    esclavo.onWrite(alEscribir);          // opcional: borrá esta línea para quitarlo

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);    // acá el UART es tarea del sketch
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    esclavo.begin();
}

void loop() {
    esclavo.task();                                              // acá ocurre todo el tráfico

    temperatura = static_cast<uint16_t>(analogRead(A0));         // WRITE: publica una medición
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: lo mismo, sin apodo

    digitalWrite(LED_BUILTIN, consigna > 500);                   // READ: usa lo que escribió el maestro
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                   // READ: bobina que escribió el maestro
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;     // entrada digital a entrada discreta
}
