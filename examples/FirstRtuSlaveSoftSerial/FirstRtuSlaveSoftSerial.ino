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
#include <SoftwareSerial.h>        // after the check: other boards do not have it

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

uint16_t registros[4];       // holding registers 0, 1, 2 and 3 live here
uint16_t bobinas[4];         // coils 0, 1, 2 and 3 live here (each one is 0 or 1)
uint32_t ultimoMostrar = 0;

SoftwareSerial bus(MB_RX, MB_TX);                        // the second serial port, in software
ModbusRtuSlave esclavo(bus, MB_UNIT, MB_BAUD, MB_DE_PIN);

// The library calls this after the master wrote.  Optional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) registros[1]++;
}

// Prints what the registers and the coils hold right now.
void mostrar() {
    Serial.print("registers:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(registros[i]); }
    Serial.print("   coils:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinas[i]); }
    Serial.println();
}

void setup() {
    Serial.begin(115200);                // the USB: serial monitor, not the bus
    Serial.print("slave ready, unit ");
    Serial.println(MB_UNIT);
    pinMode(MB_LED, OUTPUT);

    esclavo.holding(0, registros, 4);    // holding registers 0..3 are this array
    esclavo.coils(0, bobinas, 4);        // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

    bus.begin(MB_BAUD);                  // SoftwareSerial is always 8N1
    esclavo.begin(MB_BAUD);
}

void loop() {
    esclavo.task();                                      // answers the master; nothing else uses the bus

    registros[0] = static_cast<uint16_t>(millis() / 1000);   // publish: the master reads it
    digitalWrite(MB_LED, bobinas[0] ? HIGH : LOW);            // use: coil 0 is the LED

    if (millis() - ultimoMostrar >= 1000) {              // once a second, without delay()
        ultimoMostrar = millis();
        mostrar();
    }
}
