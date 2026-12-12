/*
 * EsclavoLeerEscribirTcp -- el mismo esclavo que EsclavoLeerEscribir, alcanzado por WiFi en
 * vez de RS-485.  Versión en inglés: examples/TcpSlaveReadWrite/
 *
 * Par: examples/es/EsclavoLeerEscribir/ (RS-485, capa fácil).  Los cinco casos son los mismos
 * y la idea es la misma -- el registro ES una variable del programa.  Lo único que cambia es
 * cómo llegan las tramas: por una conexión TCP en vez de un puerto serie.  Leé primero aquél.
 *
 * QUÉ HACE
 *   Publica una medición, usa una consigna que escribe un cliente, refleja una bobina en una
 *   salida, convierte una entrada digital en entrada discreta, y cuenta las escrituras que
 *   hace un cliente.
 *
 * LA ÚNICA IDEA
 *       uint16_t registros[4];
 *       uint16_t& temperatura = registros[0];     // otro nombre, los mismos dos bytes
 *       banco.addHolding(0, registros, 4);        // entrega la DIRECCIÓN, no copia
 *
 *   No hay ninguna llamada que escriba un registro ni que lo lea.  Asignar a la variable es
 *   publicar; usar la variable es consumir lo que escribió el cliente.
 *
 * DÓNDE OCURRE EL TRÁFICO
 *   Todo lo que viaja por la red ocurre dentro de task().  Un esclavo no envía nunca por su
 *   cuenta: responde al cliente que está preguntando en ese momento.
 *
 * QUIÉN CAMBIA UN VALOR, CÓMO SE ENTERA EL OTRO, CUÁNTO TARDA
 *   | quién lo cambia        | cómo se entera el otro        | cuánto tarda        |
 *   |------------------------|-------------------------------|---------------------|
 *   | este esclavo cambia    | el cliente lo lee en su       | hasta un período    |
 *   | una variable suya     | próximo sondeo                | de lectura          |
 *   | el cliente, línea con  | esta variable cambia sola     | hasta un período    |
 *   | período                | dentro de task()              | de escritura        |
 *   | el cliente, a pedido   | lo mismo, al hacer el pedido  | una transacción     |
 *
 * RESPUESTAS A LAS CUATRO PREGUNTAS
 *   1. "No veo dónde se pasa el valor de la variable al registro."
 *      No hay ningún paso.  `temperatura` ES `registros[0]`.  Mirá las dos líneas WRITE: una
 *      asigna por el apodo, la otra escribe `registros[REG_SEGUNDOS]` sin apodo alguno.
 *   2. "¿Cómo sabe la librería que cambié un valor y tiene que enviarlo?"
 *      Como esclavo no lo sabe ni lo necesita.  Responde con lo que haya en la variable
 *      cuando el cliente pregunta.
 *   3. "¿Y si el esclavo cambia un valor?"
 *      El cliente se entera en su próxima lectura, como máximo un período de sondeo después.
 *   4. "¿Y si el cliente cambia un valor?"
 *      La variable cambia sola dentro de task(), y onWrite() te avisa en el momento.
 *
 * CABLEADO
 *   Nada más que WiFi.  Sin transceptor, sin par trenzado, sin terminación.  El precio es que
 *   una falla de cable ahora es una falla de red: que no haya respuesta significa "conservá
 *   el último valor", no "el cable está cortado".
 *
 * AJUSTES DEL USUARIO
 */
#include <modbus/Modbus.h>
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

#define PIN_RELE 12          // la bobina 0 mueve esta salida
#define PIN_ENTRADA 4        // la entrada digital 0 pasa a la entrada discreta 0

// Un nombre por registro.  El primer nombre de cada área es la dirección 0.
enum : uint16_t { REG_TEMPERATURA, REG_CONSIGNA, REG_SEGUNDOS, REG_ESCRITURAS, REG_COUNT };
enum : uint16_t { COIL_RELE, COIL_COUNT };
enum : uint16_t { DI_ENTRADA, DI_COUNT };

// El almacenamiento.  Estos arreglos son del sketch; la librería sólo guarda su dirección.
uint16_t registros[REG_COUNT];
uint16_t bobinas[COIL_COUNT];
uint16_t entradas[DI_COUNT];

// Otro nombre para la misma memoria.  Sin copia, sin setter, sin getter.
uint16_t& temperatura = registros[REG_TEMPERATURA];
uint16_t& consigna    = registros[REG_CONSIGNA];
// registros[REG_SEGUNDOS] y registros[REG_ESCRITURAS] no tienen apodo a propósito.

modbus::Coil rele(bobinas[COIL_RELE]);       // se comporta como un bool, misma memoria

// Copiá este bloque tal cual: es lo único que un esclavo TCP necesita de más.
modbus::TcpServer puerto(TCP_PORT);          // escucha en 502
modbus::RegisterBank::Block bloques[3];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, 0);    // unidad 0: en TCP no hay unidad, la conexión lo es
// -------------------------------------------------------------------------------------

bool arrancado = false;                      // el escucha arranca cuando hay WiFi

// Opcional: te avisa que el cliente escribió, sin comparar valores.
void alEscribir(void*, modbus::Area area, uint16_t, uint16_t count) {
    if (area == modbus::Area::Holding) {
        registros[REG_ESCRITURAS] = static_cast<uint16_t>(registros[REG_ESCRITURAS] + count);
    }
}

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);   // la línea READ de abajo mueve este LED
    pinMode(PIN_RELE, OUTPUT);
    pinMode(PIN_ENTRADA, INPUT_PULLUP);

    banco.addHolding(0, registros, REG_COUNT);
    banco.addCoils(0, bobinas, COIL_COUNT);
    banco.addDiscretes(0, entradas, DI_COUNT);
    esclavo.onWrite(alEscribir);          // opcional

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // acá no se espera: loop() sirve cuando esté listo
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) return;              // sin delay, sin espera activa
    if (!arrancado) { esclavo.begin(); arrancado = true; }  // empieza a escuchar una sola vez

    esclavo.task();                                          // acá ocurre todo el tráfico

    temperatura = static_cast<uint16_t>(analogRead(A0));      // WRITE: publica una medición
    registros[REG_SEGUNDOS] = static_cast<uint16_t>(millis() / 1000);  // WRITE: lo mismo, sin apodo

    digitalWrite(LED_BUILTIN, consigna > 500);                // READ: usa lo que escribió el cliente
    digitalWrite(PIN_RELE, rele ? HIGH : LOW);                // READ: bobina que escribió el cliente
    entradas[DI_ENTRADA] = digitalRead(PIN_ENTRADA) ? 1 : 0;  // entrada digital a entrada discreta
}
