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
#else
  #define MB_SERIAL Serial   // Uno, Nano, ESP8266: el pin 0 recibe, el pin 1 transmite
#endif
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

uint16_t registros[4];       // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[4];         // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)

ModbusRtuSlave esclavo(MB_SERIAL, MB_UNIT, MB_DE_PIN);

// La librería la llama después de que el maestro escribió.  Opcional: si la borrás junto
// con su renglón en setup(), el esclavo funciona igual.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) registros[1]++;
}

void setup() {
    pinMode(MB_LED, OUTPUT);

    esclavo.holding(0, registros, 4);    // los registros holding 0..3 son este arreglo
    esclavo.coils(0, bobinas, 4);        // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

#if defined(ESP32)
    esclavo.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    esclavo.begin(MB_BAUD, SERIAL_8E1);
#endif
}

void loop() {
    esclavo.task();                                      // contesta al maestro; nada más usa el bus

    registros[0] = static_cast<uint16_t>(millis() / 1000);   // publicar: el maestro lo lee
    digitalWrite(MB_LED, bobinas[0] ? HIGH : LOW);       // usar: la bobina 0 es el LED
}
