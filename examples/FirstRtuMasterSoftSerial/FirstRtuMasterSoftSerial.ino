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
