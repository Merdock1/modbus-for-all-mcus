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
#include <SoftwareSerial.h>        // después del control: las otras placas no la tienen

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

uint16_t leidos[4];          // acá llegan los registros holding 0..3 del esclavo
bool bobinasLeidas[4];       // acá llegan las bobinas 0..3 del esclavo
uint16_t aEscribir[2];       // estos dos van a los registros holding 2 y 3
bool bobinasAEscribir[4];    // estas cuatro van a las bobinas 0..3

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
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   escrituras aceptadas: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "si" : "no");
}

void setup() {
    Serial.begin(115200);                // el USB: monitor serie, no el bus
    pinMode(MB_LED, OUTPUT);

    bus.begin(MB_BAUD);                  // SoftwareSerial siempre es 8N1
    maestro.begin(MB_BAUD);

    // Se describen las preguntas una vez.  Acá no sale nada: task() las manda, de a una.
    lineaLeer            = maestro.readHolding(MB_UNIT, 0, 4, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, 2, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
}

void loop() {
    maestro.task();                                      // el único lugar que usa el bus

    const uint16_t segundos = static_cast<uint16_t>(millis() / 1000);
    aEscribir[0] = segundos;                             // va al registro holding 2
    aEscribir[1] = 1234;                                 // va al registro holding 3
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
