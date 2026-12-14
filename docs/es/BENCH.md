# El banco: placas, cableado y las trampas que enseñó

El hardware detrás de cada medición de este repositorio, escrito para que una cifra se pueda
discutir.  Las herramientas del banco -- firmwares, baterías y evidencia -- no se publican:
están hechas para una placa concreta y se leerían como una recomendación.  Acá quedan el
montaje, el cableado, las trampas, y los números con su fecha y su placa.

## Placas

Nueve equipos al 2026-12-13: ocho placas y el adaptador USB a RS-485 de la PC.  Todas las
placas RS-485 comparten un mismo par A/B a 9600 baudios.

| # | Unidad | Placa | Interfaz Modbus | Módulo RS-485 | Formato | Función |
|---|---|---|---|---|---|---|
| 1 | 1 | Arduino Nano V3 (ELEGOO), ATmega328P, puente USB Holtek | SoftwareSerial: DI D8, RO D11 | MAX485, DE+RE unidos en D9 | 8N1 | esclavo |
| 2 | 2 | Arduino Nano clon, ATmega328P, CH340, bootloader viejo (57600) | UART de hardware D0/D1 | automático | 8E1 | esclavo |
| 3 | 3 | ESP8266, CP2102 | UART0 | automático | 8E1 | esclavo; Modbus TCP por WiFi; actualización por aire |
| 4 | 4 | STM32F411 Black Pill | Serial1: RO PA10, DI PA9 | automático | 8E1 | esclavo; corrida de conformidad RTU |
| 5 | 5 | ESP32-S3 DevKitC-1, CH343 | UART1: RX GPIO18, TX GPIO17 | automático | 8E1 | esclavo o maestro; Modbus TCP por WiFi; corrida de conformidad TCP |
| 6 | — | ESP32-CAM, FTDI | serie por USB | ninguno | — | pasarela TCP a serie por WiFi |
| 7 | — | Adaptador USB a RS-485 (CH340) | la PC | automático | 8E1 / 8N1 | maestro de la PC y captura del bus |
| 8 | 8 | Arduino Mega 2560 (Keyestudio) con shield Ethernet W5100 | Serial1: RX 19, TX 18 | automático | 8E1 | esclavo; el USB queda libre para el monitor |
| 9 | 9 | Waveshare RP2040 Zero, núcleo de Earle Philhower | Serial1: RX GP1, TX GP0 | automático, alimentado desde 3V3 | 8E1 | esclavo o maestro (`docs/es/PLATFORMS.md`) |

La unidad 1 va en 8N1 porque SoftwareSerial no tiene paridad, en el mismo par que los equipos
8E1.  Serial Line V1.02, 2.5 pide el mismo modo y los mismos parámetros serie en todos los
equipos de un bus, así que eso es una observación de banco, no una configuración para copiar
(ver "Dos esclavos en un bus" más abajo); en tu bus usá un solo formato.  Los dos Nano llevan
un ATmega328P (marca del chip revisada el 2026-12-13).  Modbus TCP por el
W5100 todavía no está soportado: el puerto TCP de la librería es solo WiFi (ESP8266, ESP32).

## Cableado

Todas las placas RS-485 cuelgan del mismo par A/B a través de su módulo (tabla de arriba),
con masa común.  Hasta el 2026-12-11 el S3 y el F411 estaban cableados TTL con TTL (GPIO17
del S3 a A3 del F411, GPIO18 a A2, GND con GND; 1000 de 1000 peticiones el 2026-12-06).
Desde entonces el F411 usa PA10/PA9 con un módulo RS-485 como los demás.

El Nano de la unidad 1 maneja su MAX485 a mano:

```
MAX485 DI ──▶ D8    DE+RE ──▶ D9    RO ──▶ D11
A/B ──▶ A/B del bus                  GND ── GND
```

Funciona a 9600 8N1 (fuera de Serial Line V1.02, 2.5.1): SoftwareSerial no puede con
paridad en AVR.  DE y RE están unidos con un cable, como pide docs/es/GETTING_STARTED.md
(A1, A6), así que los sketches de la guía manejan los dos con MB_DE_PIN 9.  Hasta el
2026-12-12 RE estaba en D10, movido por `RtuPort::setReceiverEnablePin(10)`; las
mediciones del 2026-12-08 se hicieron así.  Con RE suelto el receptor queda apagado y el
esclavo nunca contesta (medido el 2026-12-12).  La placa es un Nano V3 con ATmega328P y
Optiboot a 115200 (atmelavr/nanoatmega328new).

Todo va a 9600 8E1 del lado RS-485 y 8N1 en SoftwareSerial, que no puede con paridad
(8N1 está fuera de Serial Line V1.02, 2.5.1, que pide 8E1 u 8N2).  Los cables son cortos;
una trama partida o un byte corrupto en este banco es un problema de cableado o de
compilación del firmware, no de largo de línea.

## Cada firmware del banco dice qué placa es

El banco trabajó con varias placas en un mismo bus, así que un firmware que no pudiera
decir qué placa contestó no era una medición.  Todos llevaban su identidad en el registro
holding 0 (`0xB0xx`) y en la etiqueta de consola, y un script rechazaba la corrida si no.
Ese script es del banco, no de este repositorio.

## Trampas que costaron tiempo en este banco

- **Los adaptadores se mueven.**  Mapealos con `whois.py` antes de creer en una falla; una
  pasarela que contesta `0x0B` después de 500 ms es un lado RTU desconectado, no un error.
- **Un firmware viejo parece un enlace roto.**  Una pasarela se grabó con una mezcla de
  opciones de compilación; recompilar con `rm -rf .pio/build/<env>` bajó la pérdida del
  25 % a 0 en 4781 peticiones.
- **El Nano necesita tiempo después de un reset.**  Preguntando 0,5 s después del reset
  contesta 5 de 6; preguntando a los 5 s contesta 6 de 6.
- **El USB del Nano es la línea Modbus** cuando corre `nano_slave_hw`: no hay consola.
- **TLS entrante necesita una regla de firewall** en el PC (`ufw` descarta lo entrante por
  defecto) y el puerto tiene que ser mayor que 1024 si no se corre como root.
- **Dos maestros en un par corrompen las tramas.**  No preguntes a un bus RS-485 desde un
  adaptador mientras la pasarela también lo maneja.

## Lo que no está en el banco

Un tramo largo de RS-485 (los cables son cortos), un equipo Modbus que no esté hecho con
esta librería, Modbus TCP por Ethernet (el W5100 está en el banco pero la librería todavía
no lo maneja) y un servidor TLS en una placa.

### Dos esclavos en un bus: paridad mixta es una observación de banco, no una configuración soportada

Medido el 2026-12-08 con dos Nanos en el mismo par A/B:

| Placa | Unit | Paridad | HR0 | Batería |
|---|---|---|---|---|
| Nano 1, MAX485 con DE/RE manual | 1 | 8N1 | 0xB001 | **51/51**, soak 200/200 |
| Nano 2, auto-dirección en el UART de hardware | 2 | 8E1 | 0xB005 | **51/51**, soak 200/200 |

Los dos contestaron compartiendo un par de cables, **pero eso no es una configuración
que convenga copiar**.  Un bus serie espera que todos sus dispositivos usen los mismos
ajustes de línea, y esta corrida solo funcionó por una propiedad del UART por software
del AVR:

> SoftwareSerial no verifica la paridad ni el bit de parada.  Lee los ocho bits de datos,
> que son idénticos en 8N1 y en 8E1, y los entrega.  Así, el esclavo en 8N1 procesa todo
> el tráfico 8E1 como si fuera suyo, CRC incluido.

La prueba está en la misma medición: una petición enviada en 8E1 a la unit 1, que está en
8N1, **recibió respuesta** — una trama que el maestro no podía leer.  Debería haber sido
silencio.  Lo que separó a las dos placas fue el número de unidad, no la paridad.

El resumen honesto es por tanto lo contrario de una nota anterior de este documento: la
paridad mixta **no está soportada**.  Lo que el banco muestra es que un esclavo 8N1 con
SoftwareSerial participa en silencio del tráfico 8E1, y eso es una razón para tener
cuidado, no una función.  Una pasarela lo deja claro por sí sola: habla una sola paridad
en el bus, y el 2026-12-08 el banco vio al esclavo 8N1
contestando `0x0B` a través de ella.

Usa una sola paridad en todo el bus.

### Leer los contadores sin consola

En estas placas la consola USB muere en cuanto el lado RS-485 trabaja, así que los
dos esclavos del banco copian sus contadores a registros de retención.  Una lectura
de HR16..HR23 es todo el monitor, por el mismo bus, desde cualquier maestro:

| Registro | Valor |
|---|---|
| HR16 + HR17 | `rxBytes`, mitad baja y alta (32 bits) |
| HR18 | `rxFrames` |
| HR19 | `crcErrors` |
| HR20 | `framingErrors` |
| HR21 | `requests` atendidas |
| HR22 | `responses` enviadas |
| HR23 | `overrunErrors` |

HR0 sigue siendo la identidad de la placa y de HR1 en adelante sigue el mapa que
esperan las baterías.

### Un Nano con el UART de hardware no puede recibir con el USB puesto

El puente USB del Nano va cableado a D0/D1, los mismos pines que usa el UART de
hardware.  Si se pone un módulo RS-485 en esos pines, en D0 acaban dos drivers: el
`RO` del módulo y el `TX` del CH340.  Gana el CH340, así que el microcontrolador
nunca ve lo que llega por el bus.

Medido con un módulo de auto-dirección a 9600 8E1, el 2026-12-08:

| Dirección | Resultado |
|---|---|
| TX, del MCU al bus: 2238 bytes en 20 s | **perfecto**: 373 secuencias `UNA2\r\n` limpias, 0 bytes sueltos |
| RX, del bus al MCU | **nada**: el esclavo nunca oye una petición |

Así que un Nano con el UART de hardware sirve como *transmisor* con el USB puesto, y
como *esclavo* solo si se alimenta sin USB (5 V externos en VIN/5V).  Mantener el USB
obliga a bajar a `SoftwareSerial`, que es 8N1 y no puede compartir bus con
dispositivos 8E1.

Grabar también exige quitar el módulo de D0/D1 por el mismo motivo.

### Los tres esclavos del banco, y qué prueba cada uno

Medido el 2026-12-08, cada batería con un soak de 200 peticiones por el mismo
adaptador USB-RS485 (`auditor_battery.py`):

| Unit | Placa | Paridad | HR0 | Adaptador | Batería |
|---|---|---|---|---|---|
| 1 | Arduino Nano V3, ATmega328P | 8N1 | `0xB001` | MAX485 con DE/RE manual | **51/51** |
| 2 | Arduino Nano clon, ATmega328P | 8E1 | `0xB005` | auto-dirección | **51/51** |
| 3 | ESP8266EX | 8E1 | `0xB006` | auto-dirección | **51/51** |

Tres arquitecturas (AVR, AVR otra vez con otro camino de UART, Xtensa) y dos estilos
de adaptador, todas pasando la misma batería, cada una identificándose en HR0 para
que una captura nunca deje dudas de quién respondió.

Después se confirmó que las units 1 y 2 comparten un par de cables con paridades
distintas, contestando cada una sólo a su unidad.

### Modbus TCP en el ESP8266, y actualizaciones por aire

El firmware de banco del ESP8266: Modbus TCP en 502, endpoint de actualización en
`:80/update`, identidad `HR0 = 0xB006`, y los mismos contadores en HR16..HR23 que las
placas RTU.  Medido el 2026-12-08:

| Comprobación | Resultado |
|---|---|
| 100 peticiones en una conexión | **100/100** |
| Latencia, Nagle activo | mediana 50,1 ms, p95 60,5 ms |
| Latencia, tras `setNoDelay` | **mediana 5,4 ms**, p95 9,7 ms |

Los 50 ms eran Nagle reteniendo la respuesta pequeña hasta que se confirmara el
segmento anterior, con el par retrasando ese ACK.  La librería ahora desactiva Nagle
en la conexión aceptada cuando el tipo de cliente tiene `setNoDelay()`, detectado en
tiempo de compilación para no afectar a las pruebas de host ni a clientes sin él.

#### Actualizar por aire

`espota` no funciona detrás de un firewall que descarta por defecto: pide a la placa
que llame de vuelta a un puerto del PC, y esa llamada se bloquea, así que la
herramienta dice "No response from device" con la placa perfectamente sana.  Un
endpoint HTTP invierte la dirección:

```bash
curl -F "firmware=@.pio/build/esp8266tcp/firmware.bin" http://<ip>/update
```

`-F` (multipart) es obligatorio; `--data-binary` hace que el servidor bufferice todo
el cuerpo como formulario y falla.  Verificado moviendo un registro marcador: HR1 pasó
de 0x9001 a 0x9101 tras la subida.

Esto importa sobre todo en placas cuyo módulo RS-485 está en RX0/TX0: grabar por USB
obliga a desconectar el módulo cada vez, y por aire se queda donde está.
