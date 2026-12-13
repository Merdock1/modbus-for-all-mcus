/*
 * PrimerMaestroTcp -- el mismo maestro que PrimerMaestroRtu, por WiFi (Modbus TCP).
 * Versión en inglés: examples/FirstTcpMaster/
 *
 * Es el maestro de docs/es/GETTING_STARTED.md, parte B.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerEsclavoTcp/, en otra placa de la misma red WiFi.
 * Placas: familia ESP32 y ESP8266.
 *
 * QUÉ HACE, UNA VEZ POR SEGUNDO
 *   lee       los registros holding 0..3 del esclavo
 *   lee       las bobinas 0..3 del esclavo
 *   escribe   los registros holding 2..3: sus propios segundos y el número 1234
 *   escribe   las bobinas 0..3: la bobina 0 cambia cada segundo, así parpadea el LED del
 *             esclavo
 * Muestra lo leído en la consola USB (115200 baudios).  Si se corta la conexión, vuelve a
 * intentar cada dos segundos.
 *
 * AJUSTES DEL USUARIO: la red WiFi y su clave, y la dirección que mostró el esclavo.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // la misma red que el esclavo
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#ifndef SLAVE_IP
  #define SLAVE_IP IPAddress(192, 168, 1, 50)   // la dirección que mostró el esclavo
#endif
#define TCP_PORT 502         // el puerto de Modbus TCP
#define MB_UNIT 255          // por TCP directo al equipo, 255 (el esclavo contesta a cualquiera)
#define MB_PERIODO 1000      // milisegundos entre dos rondas de preguntas
#define REINTENTO_MS 2000    // milisegundos entre dos intentos de conexión
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------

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
bool listo = false;          // true si al arrancar no hubo nada mal

int8_t lineaLeer = -1;       // las cuatro "líneas" de la tabla, una por pregunta
int8_t lineaLeerBobinas = -1;
int8_t lineaEscribir = -1;
int8_t lineaEscribirBobinas = -1;
uint32_t ultimoMostrar = 0;
uint32_t ultimoIntento = 0;
bool arrancado = false;      // el maestro arranca cuando el WiFi está arriba

// Tres objetos en lugar del único del maestro RTU: la conexión, el cliente y la tabla
// de preguntas.
modbus::TcpClient puerto;
modbus::Client cliente(puerto, millis, 1000);   // 1000 ms de espera para cada respuesta
modbus::PollTable maestro(cliente);

// Muestra un renglón con todo lo que el maestro sabe del esclavo.
void mostrar() {
    if (!maestro.ok(lineaLeer)) {
        Serial.println(puerto.connected() ? "el esclavo no contesta" : "sin conexion");
        return;
    }
    Serial.print("registros:");
    for (uint8_t i = 0; i < REG_TOTAL; i++) { Serial.print(' '); Serial.print(leidos[i]); }
    Serial.print("   bobinas:");
    for (uint8_t i = 0; i < 4; i++) { Serial.print(' '); Serial.print(bobinasLeidas[i] ? 1 : 0); }
    Serial.print("   escrituras aceptadas: ");
    Serial.println(maestro.ok(lineaEscribir) && maestro.ok(lineaEscribirBobinas) ? "si" : "no");
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    // Se describen las preguntas una vez.  Acá no sale nada: task() las manda, de a una.
    lineaLeer            = maestro.readHolding(MB_UNIT, REG_SEGUNDOS, REG_TOTAL, leidos, MB_PERIODO);
    lineaLeerBobinas     = maestro.readCoils(MB_UNIT, 0, 4, bobinasLeidas, MB_PERIODO);
    lineaEscribir        = maestro.writeHolding(MB_UNIT, REG_VALOR, 2, aEscribir, MB_PERIODO);
    lineaEscribirBobinas = maestro.writeCoils(MB_UNIT, 0, 4, bobinasAEscribir, MB_PERIODO);
    listo = lineaLeer >= 0 && lineaLeerBobinas >= 0 &&
            lineaEscribir >= 0 && lineaEscribirBobinas >= 0;

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que preguntar
    if (!arrancado) { listo = cliente.begin() && listo; arrancado = true; }

    if (!puerto.connected() && millis() - ultimoIntento >= REINTENTO_MS) {
        ultimoIntento = millis();                        // no en cada vuelta: puede tardar segundos
        puerto.connect(SLAVE_IP, TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    maestro.task();                                      // manda las preguntas, de a una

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
