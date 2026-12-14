# Matriz de pruebas

El orden sigue las combinaciones que importan en una instalación real: primero
el transporte local, después las pasarelas y por último TLS.

Leyenda: **hecho** = cubierto por pruebas de host *y* medido en placa;
**host** = sólo pruebas de host; **parcial**; **pendiente**.

| # | Combinación | Qué se prueba | Estado |
|---|---|---|---|
| 1 | **RTU -> RTU** | bytes de `RtuPort`, CRC y t3.5, Client + Server | **hecho, en hardware**: cliente ESP32-S3 contra servidor STM32F411, 1000 de 1000 peticiones en 60 s |
| 2 | **TCP -> TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, cabecera partida | **hecho, en hardware**: cliente ESP32-S3 contra la pasarela ESP8266; el servidor medido con **4 conexiones simultáneas**, 45/45 |
| 3 | **RTU -> TCP** | la pasarela mapea la unidad RTU a la TCP, reenvía la PDU y devuelve la respuesta | **sólo host**: ese firmware no existe (la pasarela del banco es TCP -> RTU) |
| 4 | **TCP -> RTU** | pasarela inversa: petición TCP al cliente RTU, respuesta con el identificador original | **hecho, en hardware** |
| 5 | **Bytes RTU** | CRC bueno y malo, t3.5, límite de 256/257 bytes, ruido, difusión | **hecho, en hardware** |
| 6a | **ASCII** | bytes de cliente y servidor, LRC, LRC malo ignorado, cambio de delimitador | **hecho, en hardware** (2026-12-12): STM32F411 y ESP32-S3 a 9600 7E1, y, como prueba de compatibilidad fuera de Serial Line 2.5.2 (que pide 7 bits de datos), un Nano por SoftwareSerial a 9600 8N1 (no puede 7E1; la PC abrió 8N1 para él), 12 de 12 casos en cada uno (lectura, escritura, una excepción, un LRC malo y una trama sin terminar que no deben tener respuesta, 125 registros); después 200 de 200 consultas a 9600, 19200, 38400, 57600 y 115200 en la F411 y la S3 |
| 6 | **Bytes TCP** | MBAP, cabecera partida, tiempo límite de PDU parcial, cabeceras mal formadas, varias conexiones | **hecho, en hardware**: cabecera partida tras A9-2 y 1/2/3/4 sockets simultáneos en una ESP32-CAM, 45/45.  En una ESP32-S3 (2026-12-12): 300 conexiones que conectan, preguntan una vez y se van, 300 de 300 respondidas con uno y con cuatro clientes a la vez, y el servidor cuenta las mismas respuestas que recibieron los clientes; una conexión larga justo después de una ráfaga, 100 de 100; cuatro clientes con 500 consultas cada uno y un quinto que conecta y ocupa el lugar de la conexión más vieja sin uso.  Antes de la corrección de `errno` la misma ráfaga perdía 87 de 300 |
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
respondió, y un script rechazaba una corrida donde no se pudiera saber.  Esa herramienta es
del banco y no se publica; las mediciones y las trampas están en `docs/es/BENCH.md`.

## Medido desde entonces

- Pin DE manual con un MAX485 clásico (DE y RE unidos), en un Nano con SoftwareSerial (guía A6).
- Cinco esclavos RTU en el mismo bus, más una Mega 2560 en Serial1 (`docs/es/BENCH.md`).
- La capa fácil en los sketches RTU de la guía (STM32F411 + ESP32-S3, Nano en A6, Mega 2560,
  RP2040 Zero) y `PollTable` en su maestro TCP (ESP32-S3 + ESP32-CAM).

## Todavía sin medir en hardware


- TLS con un *servidor* TLS en placa (Arduino-ESP32 no tiene socket seguro de servidor);
- las filas 8-12 de la pasarela.

## Cobertura sólo de host

Las comprobaciones de CONF §9 (unidad 255, primera y última dirección, bloque
máximo, desbordamiento), los límites de FC03/FC10/FC17 y una prueba de fuzz de
PDU de 5000 tramas están en `test/test_core`.  La recepción RTU tiene una prueba
de fuzz de flujo aleatorio de 5000 tramas en `test/test_rtu`.

## Medido el 2026-12-08

Un solo par de cables RS-485 compartido por cuatro esclavos, y nodos WiFi por encima.

| Unit | Placa | Transporte | Identidad | Batería |
|---|---|---|---|---|
| 1 | Arduino Nano (anotado entonces como LGT8F328P; el chip es un ATmega328P, revisado el 2026-12-13) | SoftwareSerial, 9600 **8N1** | `0xB001` | **51/51**, 18/18 alternado |
| 2 | Arduino Nano | UART de hardware, 9600 **8E1** | `0xB005` | **51/51**, 18/18 alternado |
| 3 | ESP8266 | (ahora es la pasarela, ya no es esclavo) | `0xB006` | 51/51 como esclavo antes del cambio |
| 4 | STM32F411 | USART2 A2/A3, 9600 8E1 | `0xB004` | **51/51**, 18/18 alternado |
| - | Pasarela ESP8266 | TCP :502 <-> RTU 9600 8E1 | - | 36 ms por lectura desde el PC; la unit 1 contesta `0x0B` porque la pasarela habla una sola paridad y ese esclavo es 8N1 |
| - | Cliente ESP32-S3 | `TcpClientPort` por WiFi | `0xB003` | mediana 46 ms por transacción |
| - | ESP32-CAM | `TcpServerPort`, sólo WiFi | `0xB002` | 35/36, soak 200/200, hasta 4 sockets simultáneos |

Nagle, medido y no supuesto: `setNoDelay` llevó al servidor de una mediana de 50,1 ms a
5,4 ms y al cliente del S3 de unos 312 ms a 46 ms.

Por aire: tanto el ESP8266 como el ESP32 sirven actualizaciones HTTP en `:80/update`. No
se usa `espota`: necesita una llamada de vuelta a un puerto del PC y un cortafuegos que
descarta por defecto lo bloquea.

## Ejemplos bilingües, medidos en placa (2026-12-10)

No son combinaciones nuevas del protocolo, sino los ejemplos que se agregaron junto con la
guía de migración.  Cada fila dice qué placa lo corrió y qué se observó realmente.

| Ejemplo | Placa y enlace | Qué se midió |
|---|---|---|
| `SlaveReadWrite` (versión en español) | ESP8266, RS-485 9600 8E1, unidad 3 | **5/5**: dos lecturas separadas 1,6 s con el contador moviéndose (44 -> 45), escritura y relectura de 600, `onWrite()` exactamente una vez, bobina por FC01 y entrada discreta por FC02 |
| `SlaveReadWriteCore` (variante SoftwareSerial) | Nano (anotado entonces como LGT8F328P; ATmega328P), 9600 **8N1**, unidad 1, DE=D9 /RE=D10 | **5/5**, las mismas cinco comprobaciones |
| `MasterReadWriteCore` (variante de banco) | ESP32-S3 maestro en GPIO17/18, unidades 3 y 4 | **10 minutos**: 7198 tramas, 1 con CRC malo (la provocó la sonda de la PC), **0 líneas de estado en fallo**.  Una línea de escritura con período mandó 16 tramas en 8 s; una línea a pedido no mandó nada hasta que se pidió, y después una trama por pulsación |
| `TcpSlaveReadWrite` | ESP32-CAM por WiFi, puerto 502 | **6/6** por TCP: lecturas, escritura y relectura, `onWrite()`, bobina, entrada discreta, más el caudal |
| `RtuToTcpBridge` | ESP32-S3, RS-485 en GPIO17/18 más WiFi | **sólo el lado RTU**: 64 tramas en 8 s, 0 errores de CRC, una lectura cada 500 ms a cada uno de los dos esclavos.  El lado TCP no se midió: la placa dejó de asociarse al punto de acceso |

**Formato de carácter en un mismo bus.** El Nano por SoftwareSerial va en **8N1** y el resto de
las placas en **8E1**.  Un maestro configurado para un formato no puede hablar con los dos
grupos; es el hallazgo A11-2 y la librería no lo resuelve: en las pruebas de arriba ningún
maestro habló con los dos formatos sobre el mismo bus, y cada archivo de evidencia dice con qué
formato habló el maestro con cada unidad.
