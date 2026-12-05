# Modbus for All MCUs — Informe de la sesión de banco (2026-12-05)

Autor: agente editor. Destinatario: auditor y propietario.
Alcance: dos defectos de librería corregidos, cobertura de hardware sobre cuatro
placas, TLS funcionando, y una batería de herramientas para reproducirlo.

Todo lo que se afirma aquí tiene un commit y, cuando es una medición, el archivo
que la registra.  Lo que **no** está probado aparece en el apartado 6.

---

## 1. Cambios en la librería

Sólo dos archivos de `src/` cambiaron; el resto de la sesión es herramienta de
banco, documentación y evidencia.

### E-1 — `SERIAL_8E1` se truncaba en ARM (commit `25ffce5`)

`SERIAL_8E1` vale **1041** en STM32 y la cadena de configuración lo recibía en
`uint8_t`, reduciéndolo a **17** (valor inválido).  La UART se configuraba mal en
ARM y **ninguna otra arquitectura lo mostraba**: AVR, ESP32 y ESP8266 lo ocultaban.

- Cambio: el parámetro de configuración pasa a `uint32_t` en `Port::configureSerial`,
  `RtuPort`/`AsciiPort::configureSerial`, `Server::begin`, `Client::begin` y la capa
  fácil.
- Lo reveló compilar para `blackpill_f411ce`.  Verificado después en AVR, ESP32,
  ESP8266 y STM32.
- Archivos: `Port.h`, `RtuPort.*`, `AsciiPort.*`, `Server.h`, `Client.h`, `ModbusEasy.h`.

### R8-1 — la recepción RTU fallaba si `loop()` tardaba más que un carácter (commit `62da80c`)

Hallazgo del auditor (`audits/ModbusForAllMCUs-recepcion-rtu-y-banco-2026-12-05.md`).
`RtuPort::task()` medía los silencios t1.5/t3.5 con la hora en que **leía** cada
byte, no con la hora en que llegaba, así que el período del `loop()` se confundía
con un hueco en la línea.

Medido con la sonda del auditor (`audits/auditoria8-probes.cpp`):

| Velocidad | `loop()` cada | Antes | Después |
|---|---|---|---|
| 9600 | 0,1 ms | 50/50 | 50/50 |
| 9600 | **1 ms** | **0/50** | **50/50** |
| 9600 | **2 ms** | **0/50** | **50/50** |
| 9600 | **5 ms** | **0/50** | **50/50** |
| 115200 | **0,2 ms** | **0/50** | **50/50** |
| 115200 | 1 ms | 50/50 | 50/50 |

Resultado global de la sonda: **12/12 filas** (antes 5/12), 50/50 respuestas y
`framingErrors = crcErrors = 0`.

Por qué importa: los firmwares del banco tienen un `loop()` casi vacío y siempre
pasaban.  Un programa real que lea un sensor tarda 1–5 ms por vuelta y la
librería **dejaba de responder sin ningún aviso** salvo los contadores.

- Cambio: un silencio sólo cuenta cuando `task()` encuentra el búfer **vacío**; en
  el caso ambiguo (más de t3.5 con bytes pendientes) decide el CRC.  Coste: **1 `bool`**.
- Regresión: `test_rtu_slow_loop_still_receives_9600` y `..._115200` alimentan un
  carácter por vez a velocidad de línea y llaman a `task()` una vez por período de
  bucle.  **Fallan sin el cambio, pasan con él** (comprobado con `git stash`).
- Documentado en `docs/PROTOCOL.md` y su traducción, con la tabla del límite real.

### Estado de la suite

**143/143** pruebas de host (115 core/servicios + 28 transporte) con ASan/UBSan.
Presupuesto AVR intacto (`scripts/avr_budget.sh`, delta de `toString` = 1 B).

---

## 2. Cobertura de hardware

Cuatro placas, todas identificadas por el registro 0 y una etiqueta de consola.

| Placa | Interfaz | Batería | Resultado |
|---|---|---|---|
| Arduino Nano | UART hardware D0/D1, 9600 **8E1** | auditor, 51 requisitos + soak 300 | **51/51** |
| Arduino Nano | SoftwareSerial D2/D3, 8N1 | editor, 20 comprobaciones | **20/20** |
| ESP32-WROOM | UART1 GPIO16/17, 9600 8E1 | auditor 50 + soak 500 | **50/50** |
| ESP32-WROOM | servidor Modbus/TCP | batería TCP, unidad 0xFF | **9/9** |
| ESP32-S3 | pasarela TCP:502 → RS-485 | auditor 36, 4 corridas | **35–36/36** |
| STM32F411 | Serial2 A2/A3, 9600 8E1 | 12 funciones por la pasarela | **12/12** |
| Las cuatro | barrido 1200…115200 | 200 por velocidad | **200/200 cada una** |

Funciones que **no se habían probado antes en hardware**: FC22, FC23, difusión
(unidad 0), unidad 0xFF en TCP, y la pasarela TCP↔RTU completa.

### Máximo en una sola petición

| Placa | FC03 máximo | Trama | Coils (FC01) |
|---|---|---|---|
| ESP32-WROOM | **125** (techo de la norma) | 255 B | **2000** |
| ESP32-S3 (RS-485) | **125** | 255 B | **2000** |
| STM32F411 | **125** | 255 B | **2000** |
| Arduino Nano | 60 (lo que permite su RAM) | 125 B | 16 |

Por encima del límite todas responden excepción 03; pasarse del bloque, excepción
02.  **Ninguna trunca en silencio.**  El Nano no llega a 125: dos áreas de 125
registros más 2000 bobinas piden 5,3 KB y tiene 2 KB (`RAM 260,4 %`).

### Integridad del enlace

| Medición | Resultado |
|---|---|
| Pasarela S3 → F411, 4781 peticiones | **0 perdidas**, `crc=0`, `frame=0` |
| F411, contadores propios | `req == resp` en 4901 peticiones, `crc=0`, `frm=0` |
| Barrido de velocidad | 200/200 en 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 |

---

## 3. TLS

**Funciona en hardware.**  ESP32-WROOM como cliente contra un servidor en el PC,
autenticación mutua en los dos sentidos:

```
TLS connect=1  handshake=1311 ms
TLS session up
result=0 HR0=0x1000 HR1=0x1001 ok=1 bad=0
```

y el servidor registró `client 192.168.1.22 authenticated, cert CN=modbus-client.local`.

Tres causas distintas producían el mismo `-9984` opaco, todas documentadas en
`docs/TLS.md` y su traducción:

1. **SAN de tipo IP.** mbedTLS compara el nombre como texto y no acepta
   `subjectAltName = IP:…`; OpenSSL sí, por eso el mismo certificado funcionaba
   desde el PC y fallaba desde la placa.  Diagnosticado parcheando el framework
   para leer `mbedtls_ssl_get_verify_result()`, que devolvió **`0x4` =
   `BADCERT_CN_MISMATCH`**.
2. **Reloj.** Sin hora plausible falla la ventana de validez.  `set_clock.sh`
   graba la época del PC en el firmware.
3. **Servidor bloqueado en `accept()`.** Un handshake atascado paraba todas las
   conexiones y parecía que el cliente se colgaba.

Lo que **no** existe: servidor TLS en ESP32.  Arduino-ESP32 no expone socket
seguro de servidor; sólo el ESP8266 lo tiene.

---

## 4. Herramientas dejadas en el repositorio

| Archivo | Qué hace |
|---|---|
| `scripts/hw/battery_rtu_slave.py` | batería RTU completa, idempotente, comprueba eco y reporta identidad |
| `scripts/hw/battery_gateway.py` | pasarela, sin calentamiento, exige `0A` exacta |
| `scripts/hw/battery_speed.py` | barrido de velocidades |
| `scripts/hw/battery_slave_via_gateway.py` | 12 funciones a través de una pasarela |
| `scripts/hw/modbus_ascii.py` | maestro ASCII, LRC validado |
| `scripts/hw/whois.py` | dice qué placa responde en cada puerto |
| `scripts/hw/gen_certs.sh` | CA, certificados y `certs.h` con el SAN correcto |
| `scripts/hw/set_clock.sh` | época del PC en el firmware |
| `scripts/hw/tls_server.py` | servidor Modbus/TLS con auth mutua y hilos |
| `scripts/hw/firmware/` | **11** firmwares del banco, cada uno con su `platformio.ini` |

---

## 5. Correcciones a los informes del auditor

Hechos que el auditor no pudo ejecutar (no tiene acceso al banco):

- **H-1/H-5**: baterías idempotentes y con comprobación de eco → **hecho**.
- **H-2**: firmwares en el repositorio → **hecho**, 11 sketches.
- **H-3**: el calentamiento de 5 intentos ocultaba un fallo → **eliminado**; la
  primera petición es ahora una comprobación.  Destapó un fallo real de cableado.
- **H-4**: "unidad sin ruta" aceptaba cualquier respuesta → ahora exige **`0x0A`**.
- **H-6**: la UART de hardware del AVR en 8E1 → **probado, 51/51**.
- **B-1** (pérdida de ~1/1000 en la pasarela) → **0 perdidas en 4781**.

---

## 6. Lo que sigue abierto, y por qué

### B-2 — reset de una conexión con trama partida

Sólo aparece dentro de `audits/hw/run_bench.sh`, y sólo en el paso 10, que corre
justo después de arrancar el firmware del S3.

| Prueba | Resultado |
|---|---|
| 40 tramas partidas aisladas | **40/40** |
| Secuencia exacta de la batería, 10 rondas | **10/10** |
| 300 peticiones de carga y luego 20 partidas | **300/300 y 20/20** |
| `MODBUS_MAX_TCP_CLIENTS` = 4, 8, 16 | 2/6, 1/3, 1/3: no es el número de ranuras |
| Drenar la cola de aceptación | 3/6 frente a 2/6: **revertido** por no mejorar |

`frame=0` y `crc=0` en los contadores descartan la máquina de estados MBAP: el
socket se cierra antes de que los bytes lleguen a la librería.  **Dos
diagnósticos anteriores míos fueron erróneos** y están corregidos en
`scripts/hw/README.md`: culpé al agotamiento de ranuras, y parte de lo que el
auditor vio era un **cable RS-485 suelto**.

Para cerrarlo hace falta una captura de paquetes en el ESP32, o el mismo gateway
en ESP8266 para ver si el reset sigue a la plataforma.

### Sin hardware

- pin DE con un MAX485 clásico (el banco usa XY-K485 de dirección automática);
- dos esclavos en un mismo bus;
- servidor TLS en placa;
- filas 8–12 de la matriz de pruebas (pasarelas con TLS);
- Ethernet.

---

## 7. Cómo reproducir

```bash
bash audits/hw/run_bench.sh                      # banco completo, guarda evidencia
WROOM_PORT=/dev/ttyUSB1 bash audits/hw/run_bench.sh
python3 scripts/hw/whois.py                      # qué placa hay en cada puerto
~/.platformio/penv/bin/pio test -e native -e native-transport
```

El montaje, el cableado y las trampas están en `docs/BENCH.md`; las mediciones y
sus resultados en `scripts/hw/README.md`; el estado de cada combinación en
`docs/TEST_MATRIX.md`.  La evidencia cruda de las corridas del banco está en
`audits/hw/results/`.

---

## 8. Dónde está la evidencia de cada afirmación

Las corridas del banco se guardan solas en `audits/hw/results/<fecha-hora>/`, con
el entorno (commit, `lsusb`, puertos), la salida de cada batería, las tramas
enviadas y recibidas y un `00-summary.txt`.  Hay **167** archivos de evidencia de
esta sesión.

| Afirmación | Evidencia |
|---|---|
| R8-1: 12/12 filas en la sonda | `audits/auditoria8-probes.cpp` (ejecutable) + `62da80c` |
| R8-1: regresión falla sin el cambio | `test/test_rtu/test_rtu.cpp`, `test_rtu_slow_loop_still_receives_*` |
| Pasarela S3→F411: 0 perdidas en 4781 | contadores `[S3-GW] rtu rx/tx` y `[F411] req/resp` (apartado 2) |
| Nano 51/51 en 8E1 | `a01a39b` + `audits/hw/results/*-device.log` |
| WROOM 50/50, soak 500 | `audits/hw/results/` paso 30 |
| Máximo de 125 registros | `scripts/hw/firmware/*_maxregs` + apartado 2 |
| TLS mutuo funcionando | `docs/TLS.md` + `scripts/hw/gen_certs.sh`, `tls_server.py` |
| B-2: no se reproduce fuera del banco | apartado 6, con las cinco pruebas |
| Estado del banco por paso | `audits/hw/results/<corrida>/00-summary.txt` |

La última corrida completa de las cuatro placas
(`audits/hw/results/20261205-180416/`) da: pasos 11, 20, 21, 30 y 31 **PASSED**;
pasos 10 y 40 con **35/36** (B-2); paso 12 fallando por una expectativa de mapa que
ya estaba corregida en el commit siguiente.

## 9. Advertencias para quien audite

- **No he tenido acceso a un segundo par de ojos.** Todos los diagnósticos de esta
  sesión son míos, y **tres fueron erróneos** hasta que una medición los corrigió:
  culpé al agotamiento de ranuras en B-2, culpé a RSA en TLS, y culpe a la CA
  equivocada antes de mirar el SAN.  Los tres están corregidos y documentados en
  `scripts/hw/README.md` y `docs/TLS.md`, pero la corrección la he hecho yo.
- **Las mediciones son de mi banco.** El cableado, los adaptadores y las placas
  están en `docs/BENCH.md`; una medición sin ese montaje no es comparable.
- **El propietario ejecutó algunas baterías**, no todas.  Las que él corrió y las
  que no se distinguen sólo por el archivo de resultados, no por el informe.
- **No hay automatización.** `run_bench.sh` necesita que alguien ejecute los
  comandos; no hay integración continua de hardware.

---

## 10. Política de trabajo: cada firmware identifica su placa

Regla permanente del banco, escrita en `scripts/hw/firmware/board_id.h` y en
`docs/BENCH.md` (y su traducción):

| Sitio | Qué | Ejemplo |
|---|---|---|
| **Registro 0 de holding** | `0xB0xx`; el byte bajo nombra la placa | `0xB004` = STM32F411 |
| **Consola** | cada línea empieza con la etiqueta | `[F411] req=4901 resp=4901` |

Códigos: `01` Nano, `02` WROOM, `03` S3, `04` F411, `08` cualquier `*_maxregs`;
`05..07` libres.

Por qué es política y no comodidad: el ESP32-WROOM y el STM32F411 empiezan su
bloque en 0x1000, así que **el mapa no identifica la placa**.  Distinguirlos por
el mapa costó horas persiguiendo una pasarela "rota" que era otra placa en el
adaptador equivocado.

Cumplimiento comprobado con `scripts/hw/check_identities.sh`: **11/11** firmwares
identifican su placa.  Al escribir la política faltaban cinco (los cuatro
`*_maxregs` y el cliente TLS), más el gateway, que no estampaba `HR0`; los seis
están corregidos y todos compilan.

Una corrida del banco que no puede decir qué placa respondió no es una medición.
