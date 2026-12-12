/*
 * PuenteRtuATcp -- lee dos esclavos RTU y los publica a un SCADA por TCP.
 * Versión en inglés: examples/RtuToTcpBridge/
 *
 * QUÉ HACE
 *   Le pide dos registros a la unidad 2 y a la unidad 4 cada 500 ms por el bus RS-485,
 *   publica el mismo arreglo por WiFi en el puerto 502, y agrega un registro de
 *   "comunicación correcta" por esclavo para que el SCADA distinga un cero de un silencio.
 *
 * UN SOLO ARREGLO, DOS TRABAJOS
 *   Es todo el punto del ejemplo: el arreglo es donde el maestro escribe lo que lee Y el
 *   mapa que publica el lado TCP.  No hay ningún paso de copia entre los dos.
 *
 *       maestro.readHolding(2, 0, 2, &mapa[REG_A0], 500);   // el RTU escribe acá
 *       banco.addHolding(0, mapa, REG_COUNT);               // el TCP publica esto
 *
 *   Cambiá un valor en `mapa` y la próxima lectura TCP ya lo muestra.
 *
 * LOS REGISTROS DE "COMUNICACIÓN CORRECTA"
 *   Un registro que dejó de refrescarse se ve igual que un registro cuyo valor se quedó
 *   quieto.  Por eso cada esclavo tiene un registro que vale 1 mientras su línea responde y
 *   0 mientras no, calculado con ok() -- y fails() da la cantidad de fallos seguidos.
 *
 * DÓNDE OCURRE EL TRÁFICO
 *   Dos tareas: maestro.task() mueve el lado RTU y esclavoTcp.task() mueve el lado TCP.  Las
 *   dos son no bloqueantes y las dos corren en cada vuelta de loop().
 *
 * RESPUESTAS A LAS CUATRO PREGUNTAS
 *   1. "No veo dónde se pasa el valor de la variable al registro."
 *      No hay ningún paso.  El maestro escribe en `mapa` y el banco publica `mapa`; es la
 *      misma memoria en los dos extremos.
 *   2. "¿Cómo sabe la librería que cambié un valor y tiene que enviarlo?"
 *      No lo sabe.  El lado RTU pregunta en su período, y el lado TCP responde con lo que
 *      haya en `mapa` cuando el SCADA pregunta.  Sin task() no sale nada de ninguno de los
 *      dos lados.
 *   3. "¿Y si el esclavo cambia un valor?"
 *      La próxima lectura RTU lo pone en `mapa`, y la próxima lectura TCP lo muestra.  Como
 *      máximo un período RTU de retraso.
 *   4. "¿Y si el SCADA cambia un valor?"
 *      Cambiaría `mapa` dentro de esclavoTcp.task(), pero acá el mapa es del lado RTU, así
 *      que la próxima lectura lo pisaría.  Marcá el bloque como sólo lectura si el SCADA no
 *      tiene que poder escribirlo.
 *
 * CABLEADO
 *   Módulo RS-485 al bus, más WiFi.  Una placa de 5 V no alimenta directamente una de 3,3 V.
 *
 * AJUSTES DEL USUARIO
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // algunos núcleos no nombran el LED de la placa (ESP32 Dev Module: GPIO2)
#endif

// Poné tu red acá.  Relleno a propósito: nunca se suben credenciales reales.
#ifndef WIFI_SSID
  #define WIFI_SSID "TU_WIFI"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "TU_CLAVE"
#endif
#define TCP_PORT 502

#define MB_BAUD 9600
#define MB_PERIODO 500     // milisegundos entre lecturas de la misma línea
#define MB_TIMEOUT 1000    // milisegundos antes de dar por perdida una pregunta sin respuesta
#define MB_ESCLAVO_A 2
#define MB_ESCLAVO_B 4

// El puerto al que está cableado el módulo RS-485.
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 = un UART libre (la consola USB sigue funcionando)
//   STM32        Serial1 = PA10/PA9
// Este ejemplo necesita WiFi, así que corre en ESP8266 y ESP32 solamente.
#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#else
  #define MB_SERIAL Serial
#endif

// Un nombre por registro.  Los dos primeros de cada esclavo son sus datos; los últimos dos
// son salud.
enum : uint16_t { REG_A0, REG_A1, REG_B0, REG_B1, REG_OK_A, REG_OK_B, REG_COUNT };

// El arreglo único: destino de las lecturas y mapa publicado a la vez.
uint16_t mapa[REG_COUNT];

// Las tres piezas que la capa fácil esconde del lado RTU.
modbus::RtuPort puertoRtu(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client cliente(puertoRtu, millis, MB_TIMEOUT);
modbus::PollTable maestro(cliente, millis);

// El lado TCP: un servidor que publica el mismo arreglo.
modbus::TcpServer puertoTcp(TCP_PORT);
modbus::RegisterBank::Block bloques[1];
modbus::RegisterBank banco(bloques);
modbus::Server esclavoTcp(puertoTcp, banco, 0);

int8_t lineaA = -1;
int8_t lineaB = -1;
bool arrancado = false;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    puertoRtu.begin();

    // Anotar las preguntas del lado RTU.  Acá no se envía ninguna trama.
    lineaA = maestro.readHolding(MB_ESCLAVO_A, 0, 2, &mapa[REG_A0], MB_PERIODO);
    lineaB = maestro.readHolding(MB_ESCLAVO_B, 0, 2, &mapa[REG_B0], MB_PERIODO);

    banco.addHolding(0, mapa, REG_COUNT);   // el mismo arreglo, ahora publicado por TCP
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // acá no se espera: loop() sirve cuando esté listo
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;              // sin delay, sin espera activa
    if (!arrancado) { esclavoTcp.begin(); arrancado = true; }

    maestro.task();                                          // lado RTU: lee los esclavos
    esclavoTcp.task();                                       // lado TCP: responde al SCADA

    mapa[REG_OK_A] = maestro.ok(lineaA) ? 1 : 0;             // WRITE: salud del esclavo A
    mapa[REG_OK_B] = maestro.ok(lineaB) ? 1 : 0;             // WRITE: salud del esclavo B

    digitalWrite(LED_BUILTIN, mapa[REG_OK_A] && mapa[REG_OK_B]);  // los dos contestan
}
