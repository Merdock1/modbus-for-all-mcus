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

// El mapa con nombres: cada nombre es la dirección de un registro o de una bobina.
enum : uint16_t { REG_SEGUNDOS, REG_ESCRITURAS, REG_VALOR, REG_OTRO_VALOR, REG_TOTAL };
enum : uint16_t { BOBINA_LED, BOBINA_1, BOBINA_2, BOBINA_3, BOBINA_TOTAL };

uint16_t registros[REG_TOTAL];    // acá viven los registros holding 0, 1, 2 y 3
uint16_t bobinas[BOBINA_TOTAL];   // acá viven las bobinas 0, 1, 2 y 3 (cada una vale 0 o 1)
uint16_t& segundos   = registros[REG_SEGUNDOS];     // otro nombre para registros[0]
uint16_t& escrituras = registros[REG_ESCRITURAS];   // otro nombre para registros[1]
modbus::Coil led(bobinas[BOBINA_LED]);              // la bobina 0, se usa como un bool
bool listo = false;               // true si al arrancar no hubo nada mal

// Tres objetos en lugar del único del esclavo RTU: el puerto, el mapa y el esclavo.
modbus::TcpServer puerto(TCP_PORT);
modbus::RegisterBank::Block bloques[2];      // un bloque por área: registros y bobinas
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // 0: contesta a cualquier número de unidad

bool arrancado = false;      // el esclavo empieza a escuchar cuando el WiFi está arriba

// La librería la llama después de que un maestro escribió.  Opcional.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t) {
    if (area == modbus::Area::Holding) escrituras++;
}

void setup() {
    Serial.begin(115200);
    pinMode(MB_LED, OUTPUT);

    listo = banco.addHolding(0, registros, REG_TOTAL);   // los registros holding 0..3 son este arreglo
    listo = banco.addCoils(0, bobinas, BOBINA_TOTAL) && listo;   // las bobinas 0..3 son este arreglo
    esclavo.onWrite(alEscribir);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sigue cuando conecta
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;           // sin WiFi todavía: nada que atender
    if (!arrancado) {                                    // primera vuelta con WiFi: arranca una vez
        listo = esclavo.begin() && listo;
        arrancado = true;
        Serial.print("esclavo listo en ");
        Serial.print(WiFi.localIP());
        Serial.print(", puerto ");
        Serial.println(TCP_PORT);
    }

    if (!listo) {                                        // algo falló al arrancar:
        digitalWrite(MB_LED, ((millis() / 100) % 2) ? HIGH : LOW);   // el LED parpadea rápido (ver B5)
        return;
    }

    esclavo.task();                                      // contesta al maestro

    segundos = static_cast<uint16_t>(millis() / 1000);    // publicar: el maestro lo lee
    digitalWrite(MB_LED, led ? HIGH : LOW);                // usar: la bobina 0 es el LED
}
