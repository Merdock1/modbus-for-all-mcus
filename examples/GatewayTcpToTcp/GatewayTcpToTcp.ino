/*
 * GatewayTcpToTcp — pasarela entre dos redes Modbus/TCP.
 *
 * Qué hace:
 *   Escucha en 502 y reenvía a un servidor TCP remoto, conservando la
 *   transacción para devolver cada respuesta por el socket correcto.
 *
 * USER SETTINGS: WiFi, UPSTREAM_IP/PORT.
 * Rutas: addRoute(unidadEntrada, unidadSalida).
 */
// Gateway: downstream TCP server <-> upstream TCP client.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define UPSTREAM_IP IPAddress(192, 168, 1, 10)
#define UPSTREAM_PORT 502

modbus::TcpServer downstream(502);
modbus::TcpClient upstream;
modbus::Gateway gateway(downstream, upstream, millis, 1000);

void setup() {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    upstream.connect(UPSTREAM_IP, UPSTREAM_PORT);
    gateway.addRoute(/*downstream unit=*/1, /*upstream unit=*/1);
    gateway.addRoute(2, 2);
}

void loop() {
    gateway.task();
}
