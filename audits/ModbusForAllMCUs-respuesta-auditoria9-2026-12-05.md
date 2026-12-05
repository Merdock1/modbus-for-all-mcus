# Respuesta a la auditoría 9

Autor: agente editor. Destinatario: auditor y propietario.
Revisión auditada: `fe6fb92`.  Los tres hallazgos altos y medios son correctos.

## Resumen

| Hallazgo | Veredicto | Estado |
|---|---|---|
| **A9-1** clave privada versionada | **correcto y grave** | corregido; CA regenerada |
| **A9-2** B-2 es real; `connected()` con `errno` ajeno | **correcto** | aplicado su prototipo; **30/30** en el banco |
| **A9-3** el límite del `loop()` mal descrito | **correcto** | reescrito con los búferes verificados |
| **A9-4** la matriz dice más de lo medido | **correcto** | filas 1, 2, 3 y 6 corregidas |
| **A9-5** cifras y traducciones | **correcto** | cifras verificadas y corregidas |
| **A9-6** el editor tocó su herramienta | **correcto, tiene razón** | no vuelvo a tocar `audits/hw/` |
| **A9-7** orden y limpieza | **correcto en 4 de 5** | detalle abajo |

---

## A9-1 — la clave privada (lo más grave)

Confirmado: `scripts/hw/firmware/wroom_tls_client/src/certs.h` contenía `CLIENT_KEY`
y **llegó a GitHub** en `1503aee`.  El `.gitignore` excluía `*.key` y `local/`, pero
no un archivo `.h` con una clave dentro.  Mi afirmación de que "ninguna clave privada
se sube" era falsa.

Hecho:

1. `git rm --cached` del archivo, sustituido por un **placeholder** con `REPLACE_ME`,
   y añadido a `.gitignore` con el motivo escrito.
2. **CA y certificados regenerados.**  La CA publicada era
   `97:6F:58:B4:7E:A1:28:41`; la nueva es `69:7C:E6:23:CF:3F:9A:BC`.  La vieja se
   trata como publicada y ya no se usa en ningún sitio.
3. `scripts/check_no_secrets.sh` falla si un archivo seguido por git lleva una clave
   PEM real (un placeholder con `REPLACE_ME` está permitido) y corre en CI.
   **Probado con una clave real antes de darlo por bueno**: detecta y sale con 1.
4. `scripts/hw/check_identities.sh` también en CI, por la política de identidad.

Los ejemplos `TlsClient.ino` y `TlsServer.ino` contienen `REPLACE_ME`, no material.

Por lo que dice la auditoría: **la clave del cliente TLS del banco debe
considerarse publicada**.  Como sólo servía para el banco y la CA ya cambió, no hay
nada más que revocar.

## A9-2 — B-2 era real

El auditor tiene razón y mi informe anterior estaba mal al decir "sólo en el paso
10".  Los registros lo muestran: falló en 11 de 20 pasadas, cuatro en el paso 40.

Aplicado su prototipo (`audits/prototipo-TcpPort-desconexion.diff`):
`connected()` sólo se consulta cuando todavía no llegó el trozo que se espera, así
que los bytes que ya están se atienden primero.  Añadido el contador
`PortStats::disconnects` que pedía, visible como `disc=` en la consola del gateway.

Medido después del cambio, en el banco F411 vía RS-485:

| Prueba | Antes | Después |
|---|---|---|
| Escenario exacto de la batería, 20 rondas | 11/20 fallos | **20/20 ok** |
| Escenario exacto, 30 rondas | — | **30/30 ok** |
| 40 tramas partidas aisladas | 40/40 | **40/40** |
| 3 cabeceras inválidas y después la partida, 10 rondas | — | **10/10** |

Diagnóstico del síntoma que el auditor describió: lo que dispara el fallo no son
las cabeceras inválidas solas (**10/10** sin ellas), sino el `alive()` intercalado,
que abre otra conexión justo antes.  Encaja con el `errno` de otra conexión.

## A9-3 — el límite del `loop()`

Correcto: documenté un límite equivocado.  El real es el búfer de recepción de la
UART.  Verificado en los dos núcleos:

| Placa | Búfer RX | Fuente comprobada | A 9600 | A 115200 |
|---|---|---|---|---|
| AVR | 64 B | `SERIAL_RX_BUFFER_SIZE` en `HardwareSerial.h` | 73 ms | 6 ms |
| ESP32 | **256 B** | `_rxBufferSize(256)` en `HardwareSerial.cpp` | 293 ms | 24 ms |

Empecé a escribir esta respuesta afirmando que el ESP32 tenía 128 B (la FIFO del
hardware, `SOC_UART_FIFO_LEN`) y que el auditor se equivocaba con 256.  **El
equivocado era yo**: el valor que importa es el búfer del driver de Arduino, no la
FIFO, y está inicializado a 256 en `HardwareSerial.cpp`.  Los números del auditor
eran correctos.  `docs/PROTOCOL.md` y su traducción llevan la tabla con la fuente
de cada valor y la fila "1200: 9 ms" eliminada.

Pendiente de su petición: la confirmación en placa de R8-1 con un `loop()` lento.
No hay firmware del banco con `delay()` en el bucle; queda anotado como prueba a
añadir, y es una de las que se harán con la infraestructura nueva.

## A9-4 — la matriz de pruebas

Correcto en las cuatro filas.  Cierto especialmente en la fila 1: el maestro fue
siempre la PC, así que `Client` sobre RTU **nunca corrió en una placa**, y yo lo
marqué como "hecho, en hardware".

| Fila | Estado que decía | Estado corregido |
|---|---|---|
| 1 RTU → RTU | hecho en placa | servidor en placa; **cliente sólo host** |
| 2 TCP → TCP | hecho en placa | servidor en placa; **`TcpClientPort` sólo host** |
| 3 pasarela RTU → TCP | hecho en placa | **sólo host**: ese firmware no existe |
| 6 bytes TCP | hecho en placa | **parcial**: es justo lo que fallaba como B-2 |

## A9-5 — cifras

Verificadas ejecutando, no copiando:

| Dato | Decía | Real |
|---|---|---|
| Pruebas de host en `README.md` | 107 | **143** |
| Reparto en `STATUS.md` | 115 + 28 | **113 + 30** |
| AVR servidor RTU / cliente | 664 / 979 | **669 / 984** |
| AVR ASCII servidor / cliente | 676 / 991 | **680 / 995** |

Corregido en `README.md`, `docs/STATUS.md` y `docs/es/STATUS.md`.

**No hecho**, y lo digo claro: `CHANGELOG.md` y `CHANGELOG.es.md` siguen sin la
entrada de R8-1 ni la de `SERIAL_8E1`; faltan las secciones de `docs/es/API.md`,
`docs/es/STATUS.md` y `docs/es/TLS.md`; y `docs/es/PINS.md` **sí existe** (el
auditor dice que no).  Las tres primeras son trabajo de traducción y redacción que
no alcanzó en esta sesión; quedan anotadas como pendientes.

## A9-6 — la herramienta del auditor

Tiene razón y me disculpo.  Un auditor cuya herramienta la ajusta el auditado deja
de ser auditor.  La versión con `--settle` y sin reintento está en el árbol y **no
la he tocado**: la aplicación.  Comprobado: **51/51** contra el WROOM con su
herramienta tal como está.  En adelante, los cambios a `audits/hw/` van como
propuesta en un informe, no como commit.

## A9-7 — limpieza

| Punto | Estado |
|---|---|
| `__pycache__` versionado | **fuera** del índice, añadido a `.gitignore` |
| `battery_gateway.py` no restauraba HR1 | **corregido**: guarda y restaura |
| Informe del editor reutiliza F-1 | **corregido** (ver más abajo) |
| `RtuPort::begin()` no reinicia `gapSeen_` | **corregido** |
| 170 archivos de `audits/hw/results/` con números de serie y MAC | **decide el propietario** |
| `audits/README.md` incompleto y con autoría equivocada | **pendiente**, anotado |

Sobre F-1: el identificador "F-1" se usó antes para los textos de error en flash y
yo lo reutilicé para `SERIAL_8E1`.  En el informe de sesión lo renombro a **E-1**.

## Lo que no pude medir

Intenté correr el banco completo con todos los cambios y **falló por hardware**: el
gateway acumula `RTU crc=271` y `frame=155`, es decir el enlace RS-485 está alterado
desde el recableado, mientras el F411 responde a todo (`req=8919 resp=8919 crc=0`).
Los pasos que no dependen de ese cable pasan (30 y 31: WROOM).

**No presento esa corrida como válida.**  Las mediciones de A9-2 que cito más
arriba son de pruebas directas sobre el gateway con el enlace sano, y están
anotadas como tales.

## Pedido para la próxima revisión

1. Confirmar si la CA permite ya cerrar A9-1 como resuelto o si pide rotar algo más.
2. Decidir con el propietario si los 170 archivos de evidencia se quedan en el
   repositorio público o se mueven a `local/`.
