/*
 * GatewayRtuToTcp — pasarela RTU -> TCP.
 *
 * Qué hace:
 *   Un maestro RTU entra por Serial1 (unidad 1) y la petición se reenvía a un
 *   servidor TCP. La respuesta vuelve al maestro RTU.
 *
 * USER SETTINGS: WiFi, UPSTREAM_IP/PORT, MB_SERIAL, MB_BAUD.
 * Ruta: gateway.addRoute(unidadRTU, unidadTCP).
 *
 * Interfaz: el bus RTU y el socket TCP son independientes; el gateway conserva
 * el transaction id/peer del lado TCP y la unidad del lado RTU.
 */
// Gateway: downstream RTU server <-> upstream TCP client.
// A Modbus RTU master talks to this device; requests are forwarded to a TCP server.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define UPSTREAM_IP IPAddress(192, 168, 1, 10)
#define UPSTREAM_PORT 502

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #define MB_RX 16
  #define MB_TX 17
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif
#define MB_BAUD 9600

modbus::RtuPort rtu(MB_SERIAL, -1, true, MB_BAUD);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis, 1000);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8N1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD);
#endif
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    tcp.connect(UPSTREAM_IP, UPSTREAM_PORT);
    gateway.addRoute(/*RTU unit=*/1, /*TCP unit=*/1);
}

void loop() {
    gateway.task();
}
