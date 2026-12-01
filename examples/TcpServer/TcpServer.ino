/*
 * TcpServer — servidor Modbus/TCP sobre WiFi (ESP8266/ESP32).
 *
 * Qué hace:
 *   Escucha en el puerto 502 y expone holding 0 y coil 0 a un SCADA.
 *   MBAP: transaction id, protocolo 0, longitud, unit id.
 *
 * USER SETTINGS: WIFI_SSID y WIFI_PASSWORD.
 * Prueba: un cliente Modbus/TCP apuntando a la IP del ESP, puerto 502.
 *
 * Memoria: este ejemplo no está pensado para AVR de 2 KB.
 */
// TCP server (slave) on ESP8266/ESP32 WiFi.
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

// USER SETTINGS: editar los valores siguientes
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"

modbus::TcpServer port(502);
modbus::RegisterBank bank;
modbus::Server server(port, bank, 0);

void setup() {
    bank.add(modbus::holding(0), 1234);
    bank.add(modbus::coil(0), 0);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(200);
    server.begin();
}

void loop() {
    server.task();
}
