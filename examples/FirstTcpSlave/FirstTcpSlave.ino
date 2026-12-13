/*
 * FirstTcpSlave -- the same slave as FirstRtuSlave, reached over WiFi (Modbus TCP).
 * Spanish version: examples/es/PrimerEsclavoTcp/
 *
 * This is the slave of docs/GETTING_STARTED.md, part B.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstTcpMaster/, on another board of the same WiFi network.
 * Boards: ESP32 family and ESP8266.
 *
 * THE MAP (the same as FirstRtuSlave)
 *   holding register 0   seconds since this board started    this board writes it
 *   holding register 1   how many times a master wrote        this board writes it
 *                        registers
 *   holding register 2   a value the master writes            the master writes it
 *   holding register 3   another value the master writes      the master writes it
 *   coil 0               the on-board LED                     the master writes it
 *   coils 1 to 3         free; the master writes them         the master writes them
 *
 * When the WiFi is up it prints its address on the USB console (115200 baud):
 *     slave ready at 192.168.1.50, port 502
 * That address goes into the master.
 *
 * USER SETTINGS: the WiFi network and its password.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // your network; never publish the real one
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // the Modbus TCP port
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // some cores do not name the on-board LED
#endif

// The map by name: each name is the address of one register or one coil.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // holding registers 0, 1, 2 and 3 live here
uint16_t bobinas[BOBINA_TOTAL];   // coils 0, 1, 2 and 3 live here (each one is 0 or 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // another name for registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // another name for registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // coil 0, used like a bool
bool listo = false;               // true when starting found nothing wrong

// Three objects instead of the one of the RTU slave: the port, the map and the slave.
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // one block per area: registers and coils
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: answers any unit number

bool arrancado = false;      // the slave starts listening once the WiFi is up

// The library calls this after a master wrote.  Optional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // holding registers 0..3 are this array
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // coils 0..3 are this array
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no waiting here: loop() goes on when it is up
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to serve
    if (!arrancado) {                                    // first pass with WiFi: start once
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("slave ready at ");
        Serial.print(WiFi.localIP());
        Serial.print(", port ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    esclavo.task();                                      // answers the master

    segundos = static_cast<uint16_t>(millis() / 1000);    // publish: the master reads it
    digitalWrite(MB_LED, led ? HIGH : LOW);                // use: coil 0 is the LED
}
