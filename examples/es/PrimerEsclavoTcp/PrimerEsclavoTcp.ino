/*
 * PrimerEsclavoTcp -- el mismo esclavo que PrimerEsclavoRtu, por WiFi (Modbus TCP).
 * Versión en inglés: examples/FirstTcpSlave/
 *
 * Es el esclavo de docs/es/GETTING_STARTED.md, parte B.  La guía lo arma paso a paso y
 * explica cada línea; este archivo es el resultado terminado.
 * Pareja: examples/es/PrimerMaestroTcp/, en otra placa de la misma red WiFi.
 * Placas: familia ESP32 y ESP8266.
 *
 * EL MAPA (el mismo de PrimerEsclavoRtu)
 *   registro holding 0   segundos desde que arrancó la placa   lo escribe esta placa
 *   registro holding 1   cuántas veces un maestro escribió      lo escribe esta placa
 *                        registros
 *   registro holding 2   un valor que escribe el maestro        lo escribe el maestro
 *   registro holding 3   otro valor que escribe el maestro      lo escribe el maestro
 *   bobina 0             el LED de la placa                     la escribe el maestro
 *   bobinas 1 a 3        libres; las escribe el maestro         las escribe el maestro
 *
 * Cuando el WiFi está arriba muestra su dirección en la consola USB (115200 baudios):
 *     esclavo listo en 192.168.1.50, puerto 502
 * Esa dirección va en el maestro.
 *
 * AJUSTES DEL USUARIO: la red WiFi y su clave.
 */
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// ---- AJUSTES DEL USUARIO -----------------------------------------------------------
#ifndef WIFI_SSID
  #define WIFI_SSID "YOUR_SSID"          // tu red; nunca publiques la real
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_PASSWORD"
#endif
#define TCP_PORT 502                     // el puerto de Modbus TCP
#define MB_LED LED_BUILTIN   // el LED que muestra el resultado; si el de la placa no
                             // prende, un LED y una resistencia de 330 ohm en un pin libre
// ------------------------------------------------------------------------------------

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2      // algunos núcleos no le ponen nombre al LED de la placa
#endif

uint16_t registros[4];       // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[4];         // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)

// Tres objetos en lugar del único del esclavo RTU: el puerto, el mapa y el esclavo.
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // un bloque por área: registros y bobinas
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: contesta a cualquier número de unidad

bool arrancado = false;      // el esclavo empieza a escuchar cuando el WiFi está arriba

// La librería la llama después de que un maestro escribió.  Opcional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) registros[1]++;
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    banco.addHolding(0, registros, 4);   // los registros holding 0..3 son este arreglo
    banco.addCoils(0, bobinas, 4);       // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que atender
    if (!arrancado) {                                    // primera vuelta con WiFi: arranca una vez
        esclavo.begin();
        arrancado = true;
        Serial.print("esclavo listo en ");
        Serial.print(WiFi.localIP());
        Serial.print(", puerto ");
        Serial.println(TCP_PORT);
    }

    esclavo.task();                                      // contesta al maestro

    registros[0] = static_cast<uint16_t>(millis() / 1000);   // publicar: el maestro lo lee
    digitalWrite(MB_LED, bobinas[0] ? HIGH : LOW);       // usar: la bobina 0 es el LED
}
