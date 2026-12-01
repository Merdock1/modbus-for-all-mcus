/*
 * GatewayTcpToRtu — pasarela TCP -> RTU (SCADA hacia esclavos serie).
 *
 * Qué hace:
 *   Escucha Modbus/TCP en 502, reenvía al bus RTU y devuelve la respuesta.
 *   Las peticiones TCP concurrentes se serializan en una cola FIFO.
 *
 * USER SETTINGS: WiFi, MB_SERIAL, MB_BAUD.
 * Ruta: gateway.addRoute(unidadTCP, unidadRTU).
 *
 * Si la unidad no tiene ruta: silencio en serie y 0A en TCP (según el maestro).
 */
// Gateway: downstream TCP server <-> upstream RTU client.
// A SCADA TCP master reaches RTU slaves through this device.
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"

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

modbus::TcpServer tcpServer(502);
modbus::RtuPort rtu(MB_SERIAL, -1, true, MB_BAUD);
modbus::Gateway gateway(tcpServer, rtu, millis, 1000);

void setup() {
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8N1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD);
#endif
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);

    gateway.begin();
    gateway.addRoute(/*TCP unit=*/1, /*RTU unit=*/1);
}

void loop() {
    gateway.task();
}
