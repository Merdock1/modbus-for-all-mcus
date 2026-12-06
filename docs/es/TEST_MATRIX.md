# Matriz de pruebas

El orden sigue las combinaciones que importan en una instalación real: primero
el transporte local, después las pasarelas y por último TLS.

Leyenda: **hecho** = cubierto por pruebas de host *y* medido en placa;
**host** = sólo pruebas de host; **parcial**; **pendiente**.

| # | Combinación | Qué se prueba | Estado |
|---|---|---|---|
| 1 | **RTU -> RTU** | bytes de `RtuPort`, CRC y t3.5, Client + Server | **parcial**: servidor en placa con `loop()` lento (36/36 y 200/200); maestro en placa sólo FC03 |
| 2 | **TCP -> TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, cabecera partida | servidor en placa; **`TcpClientPort` sólo host** |
| 3 | **RTU -> TCP** | la pasarela mapea la unidad RTU a la TCP, reenvía la PDU y devuelve la respuesta | **sólo host**: ese firmware no existe (la pasarela del banco es TCP -> RTU) |
| 4 | **TCP -> RTU** | pasarela inversa: petición TCP al cliente RTU, respuesta con el identificador original | **hecho, en hardware** |
| 5 | **Bytes RTU** | CRC bueno y malo, t3.5, límite de 256/257 bytes, ruido, difusión | **hecho, en hardware** |
| 6a | **ASCII** | bytes de cliente y servidor, LRC, LRC malo ignorado, cambio de delimitador | host |
| 6 | **Bytes TCP** | MBAP, cabecera partida, tiempo límite de PDU parcial, cabeceras mal formadas, varias conexiones | **parcial**: es lo que fallaba como B-2; la trama partida pasa 30/30 tras A9-2 |
| 7 | **TLS -> TLS** | handshake real, autenticación mutua, MBAP sobre TLS | **hecho, en hardware** (cliente ESP32 contra un servidor en el PC; el ESP32 no tiene servidor TLS) |
| 8 | **RTU -> TLS** | servidor RTU de la pasarela al cliente TLS | pendiente |
| 9 | **TLS -> RTU** | servidor TLS de la pasarela al cliente RTU | sólo ESP8266; pendiente |
| 10 | **TCP -> TLS** | servidor TCP de la pasarela al cliente TLS | pendiente |
| 11 | **TLS -> TCP** | servidor TLS de la pasarela al cliente TCP | sólo ESP8266; pendiente |
| 12 | **Mezcla simultánea** | dos pasarelas (RTU<->TCP y RTU<->TLS) y un agregador compartiendo banco | pendiente |
| 13 | **TCP externo** | servidor POSIX + cliente Python independiente | hecho |

## Hardware medido el 2026-12-05

Cuatro placas, todas identificadas por el registro 0 (`0xB0xx`) y una etiqueta en
la consola:

| Placa | Interfaz | Batería | Resultado |
|---|---|---|---|
| Arduino Nano | UART de hardware D0/D1, 9600 **8E1** | auditor, 51 requisitos + soak 300 | **51/51** |
| Arduino Nano | SoftwareSerial D2/D3, 9600 8N1 | editor, 20 comprobaciones | **20/20** |
| ESP32-WROOM | UART1 GPIO16/17, 9600 8E1 | auditor 50 requisitos + soak 500 | **50/50** |
| ESP32-WROOM | servidor Modbus/TCP por WiFi | batería TCP, unidad 0xFF, identificadores | **9/9** |
| ESP32-S3 | pasarela TCP:502 a RS-485 | auditor 36 requisitos, 4 corridas | **35-36/36** |
| STM32F411 | Serial2 A2/A3, 9600 8E1 | 12 funciones por la pasarela | **12/12** |
| Las cuatro | barrido 1200..115200 | 200 peticiones por velocidad | **200/200 cada una** |
| Las cuatro | FC03 máximo en una petición | techo del protocolo | **125 registros y 2000 bobinas** en WROOM, S3 y F411; 60 en el Nano (2 KB de RAM) |
| ESP32-WROOM | cliente TLS contra el PC, autenticación mutua | MBAP sobre TLS | **funciona**, handshake de 1311 ms |
| Pasarela ESP32-S3 | 4781 peticiones bajo carga | pérdidas y errores | **0 perdidas**, `crc=0`, `frame=0` |

Cada firmware del banco publica su identidad para que un registro diga qué placa
respondió; `scripts/hw/whois.py` la imprime por puerto.  Las baterías, las
mediciones y las trampas encontradas están en `scripts/hw/README.md`.

## Todavía sin medir en hardware

- pin DE manual con un MAX485 clásico (el banco usa XY-K485 de dirección automática);
- dos esclavos en el mismo bus;
- ASCII en una placa;
- la capa fácil y `PollTable` en un sketch;
- TLS con un *servidor* TLS en placa (Arduino-ESP32 no tiene socket seguro de servidor);
- las filas 8-12 de la pasarela.

## Cobertura sólo de host

Las comprobaciones de CONF §9 (unidad 255, primera y última dirección, bloque
máximo, desbordamiento), los límites de FC03/FC10/FC17 y una prueba de fuzz de
PDU de 5000 tramas están en `test/test_core`.  La recepción RTU tiene una prueba
de fuzz de flujo aleatorio de 5000 tramas en `test/test_rtu`.
