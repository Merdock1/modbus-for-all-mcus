/*
 * FirstTcpMaster -- the same master as FirstRtuMaster, talking over WiFi (Modbus TCP).
 * Spanish version: examples/es/PrimerMaestroTcp/
 *
 * This is the master of docs/GETTING_STARTED.md, part B.  The guide builds it step by step
 * and explains every line; this file is the finished result.
 * Pair: examples/FirstTcpSlave/, on another board of the same WiFi network.
 * Boards: ESP32 family and ESP8266.
 *
 * WHAT IT DOES, ONCE A SECOND
 *   reads   holding registers 0..3 of the slave
 *   reads   coils 0..3 of the slave
 *   writes  holding registers 2..3: its own seconds and the number 1234
 *   writes  coils 0..3: coil 0 changes every second, so the slave's LED blinks
 * It prints what it read on the USB console (115200 baud).  If the connection drops it
 * tries again every two seconds.
 *
 * USER SETTINGS: the WiFi network and its password, and the address the slave printed.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- USER SETTINGS ---------------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // the same network as the slave
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // the address the slave printed
#endif
#define TCP_PORT 502         // the Modbus TCP port
#define MB_UNIT 255          // on TCP straight to the device, 255 (the slave answers any)
#define MB_PERIODO 1000      // milliseconds between two rounds of questions
#define REINTENTO_MS 2000    // milliseconds between two connection attempts
#define MB_LED LED_BUILTIN   // the LED that shows the result; if the board's own LED
                             // does not light, an LED and a 330 ohm resistor on a free pin
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // some cores do not name the on-board LED
#endif

// The slave's map by name: the same names as in the slave sketch.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };

uint16_t leidos[REG_TOTAL];  // holding registers 0..3 of the slave land here
bool bobinasLeidas[4];       // coils 0..3 of the slave land here
uint16_t aEscribir[2];       // these two go to holding registers 2 and 3
uint16_t& valor     = aEscribir[0];   // goes to REG_VALOR (holding register 2)
uint16_t& otroValor = aEscribir[1];   // goes to REG_OTRO_VALOR (holding register 3)
bool bobinasAEscribir[4];    // these four go to coils 0..3
bool listo = false;          // true when starting found nothing wrong

int8_t lineaLeer = -1;       // the four "lines" of the table, one per question
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;
uint32_t ultimoIntento = 0;
bool arrancado = false;      // the master starts once the WiFi is up

// Three objects instead of the one of the RTU master: the connection, the client and
// the table of questions.
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms to wait for each answer
modbus::PollTable maestro(cliente);

// Prints one line with everything the master knows about the slave.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.println(puerto.connected() ? "the slave does not answer" : "not connected");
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
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    // Describe the questions once.  Nothing is sent here: task() sends them, one at a time.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // no waiting here: loop() goes on when it is up
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // no WiFi yet: nothing to ask
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // not on every pass: it can take seconds
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // something failed while starting:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // the LED blinks fast (see B5)
        return;
    }

    maestro.task();                                      // sends the questions, one at a time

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
