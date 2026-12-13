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
