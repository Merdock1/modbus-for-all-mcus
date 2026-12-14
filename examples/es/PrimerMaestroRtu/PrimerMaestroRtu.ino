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
