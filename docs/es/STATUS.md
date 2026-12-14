# Estado — 5.0.0-beta.3

Alcance completado: **RTU, ASCII y TCP** servidor/cliente, gateway y agregador,
desde ATmega328P (Nano/Uno) hasta ESP32. TLS es experimental y no forma parte
del núcleo listo para producción.

## Evidencia

| Comprobación | Resultado |
|---|---|
| Tests host | **204** informados (143 core/servicios + 61 transporte), ASan/UBSan; 201 distintos, porque 3 pruebas de configuración corren en los dos entornos |
| Ejemplos | **175** compilaciones en `scripts/build_examples.sh` (Uno, Nano, Mega 2560, Blue Pill, Black Pill, ESP32, ESP32-S3, ESP8266), las corre CI |
| AVR | RTU servidor 666 B; cliente RTU 984 B; ASCII servidor 677 B; cliente ASCII 995 B |
| Interoperabilidad | servidor POSIX + cliente Python independiente; pymodbus 3.16 |
| CI | host + presupuesto AVR + transporte + compilación estricta + ejemplos |
| **Hardware** | 2026-12-05: cuatro placas, Nano, ESP32-WROOM, ESP32-S3, STM32F411 (`docs/es/TEST_MATRIX.md`, `docs/es/BENCH.md`); 2026-12-12: casos de conformidad en ESP32-S3 (TCP) y STM32F411 (RTU) (`docs/es/CONFORMANCE.md`) |
| Esclavo RTU, medido | Nano 51/51 (8E1 por la UART de hardware) y 20/20 (8N1); WROOM 50/50 con soak de 500 |
| Pasarela, medida | S3 al F411: 0 perdidas de 4781 peticiones, `crc=0`, `frame=0`; 35-36 de 36 requisitos |
| FC03 maximo en una peticion | 125 registros y 2000 bobinas en WROOM, S3 y F411; 60 registros en el Nano (2 KB de RAM) |
| TLS, medido | cliente ESP32-WROOM contra un servidor en el PC, autenticacion mutua, MBAP sobre TLS funcionando |

## Estado de las auditorías

- **C1–C5**: corregidos (bucle FC2B, ADU RTU de 256 bytes, límites de
  fichero/FC17, copias de pila/Frame).
- **A1–A11**: formato FC18, FC10/17 atómicos, política y cola de la pasarela,
  excepciones, eco y difusión del cliente, tokens TCP, FC15/FC2B.  A9 se reabrió
  en la reauditoría del 2026-12-01; el modo sólo escucha, el orden de eventos, los
  bytes APP y los contadores 0x0B-0x12 están corregidos (0x10/0x11 desde
  resultados NAK/ocupado, 0x12 desde desbordamientos del puerto).
- **M1/M2/M6/M7, N2/N8/N9/N10/N11**: corregidos.
- **CONF §9**: primera y última dirección, bloque máximo, desbordamiento,
  unidad 255.
- Humo de fuzz: 5000 tramas PDU + 5000 flujos RTU.

## Auditoría integral 2026-12-02 (5.0.0-beta.2)

- **T1**: `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto remoto, slot
  de conexión, TLS y rol de aplicación); TCP/TLS lo rellenan. La extracción del
  rol X.509 en el servidor sigue pendiente.
- **T2/G1**: bloques de sólo lectura, `setReadOnly()` global y
  `WriteValidator` por valor; FC05/06/0F/10/16/17 rechazan antes de cambiar el
  banco (atómico): sólo lectura o bloqueado -> 02 (03 hasta 5.0.0-beta.3),
  validador -> su propio resultado.
- **T4**: un `begin()` rechazado bloquea `task()` hasta un begin correcto.
- **T5**: FC2B informa un único byte de conformidad; los objetos que no caben en
  una PDU se omiten en vez de crear una página siguiente inalcanzable.
- **T6**: los ejemplos TLS sincronizan el reloj antes del handshake.
- **T7**: el ejemplo de servidor del README llama a `server.begin()`.
- **M2/M3**: guarda t1.5 intra-trama, silencio t3.5 antes de DE/RE y descarte de
  respuestas tardías en serie.
- **M8/N3/N5/N6/N7**: FC11 con capacidad y orden correcto, validación de
  archivo/registro en FC14/15, sin callback en fallo de envío,
  `setNextTimeout()` y `serverId()` con capacidad.
- **O1/O2/O3**: RTU recibe en la trama, el Server no guarda otra trama y el
  Client sólo guarda la petición. Medido en Nano en ese momento: 668 B servidor RTU (antes
  1155), 983 B cliente RTU (antes 1470); las cifras actuales están en la tabla de arriba.

## Contraste de auditorías 2026-12-02 (auditoría 5)

El informe externo reprodujo once defectos sobre la versión `5.0.0-beta.2`. Todo el bloque A
está corregido con pruebas de regresión:

- **MF-31**: `RtuPort::task()` ya no lee sobre una trama no entregada;
  `AsciiPort` tiene la misma guarda. Era una regresión de O1.
- **MF-01**: la IPv4 se formatea con `IPAddress::operator[]`; el stub del host
  ahora reproduce la unión little-endian real de los cores Arduino.
- **MF-02**: una escritura TCP/TLS parcial cierra la conexión y suma
  `protocolErrors`; no se intenta resincronizar.
- **MF-03**: el broadcast del Gateway pasa por `Client::requestRaw()`, respeta
  turnaround/pendiente, rechaza lecturas broadcast y usa la cola FIFO.
- **MF-09**: `onAuthorizeRequest` ve el rango completo; para FC17 los hooks
  antiguos se llaman dos veces (lectura y escritura) y ambos deben autorizar.

Bloque B/C: **MF-04** servidor bloqueado hasta `begin()`; **MF-05** contador de
overrun acumulado por diferencia; **MF-06** `RegisterBank::update()` permite al
propietario refrescar un mapa de sólo lectura sin abrir la escritura remota;
**MF-07** FC15 valida todos los subpedidos antes de escribir; **MF-08** FC08
valida longitud, datos de restart y delimitador ASCII; **MF-10** reparto
rotatorio de clientes TCP; **MF-11** `peer==0` ya no elige un cliente;
**MF-12** cruce de 0xFFFF y `count()` de 32 bits; **MF-13** TX actualiza
`lastByteUs_` y la colisión con una trama pendiente cuenta como overrun;
**MF-15** CR sólo antes del delimitador ASCII; **MF-16** argumentos inválidos
fijan `lastError()`; **MF-20** TLS informa el puerto real; **MF-21** campo
muerto eliminado. MF-17/18/19 quedan como contratos documentados.

**onWrite (2026-12-03):** aviso opcional `Server::onWrite` tras una escritura
aceptada de FC05/06/0F/10/16/17, después de la respuesta. Activado por defecto;
se apaga con `MODBUS_ENABLE_ON_WRITE=0` (coste cero). Medido en Uno: 4 B de RAM
/ 230 B de flash. Nuevo ejemplo `RtuServerOnWrite`.

**Observaciones de verificación (2026-12-03):** V-1 FC08 restart registra
siempre el evento 00 (0000 conserva el log, FF00 lo borra primero); V-2
documentados ruta/cola del broadcast en Gateway; V-3 ASCII conserva la siguiente
trama completa.

## Cambios de API ratificados por el propietario (2026-12-03)

El propietario ratificó los cuatro cambios de API propuestos tras la auditoría 5:

1. `RegisterBank::update()` para refresco del propietario en mapas ReadOnly.
2. `Server::onAuthorizeRequest()` con rango completo (los hooks antiguos de FC17
   mantienen la doble invocación).
3. `RegisterBank::count()` con retorno `uint32_t`.
4. Callback de broadcast inmediato como contrato documentado (sin respuesta
   diferida).

## Reauditoría 2026-12-01

- **R1/R2**: límite de PDU ASCII corregido; el decodificador en flujo cabe en el
  Nano (1053/1230 B).
- **R3**: FC08/03 cambia el delimitador **final** (`CHAR 00`) y lo devuelve bien.
- **R4/R5**: el modo sólo escucha suprime todas las respuestas salvo procesar
  FC08/01; el contador de eventos cuenta los mensajes correctos; el registro de
  eventos va de más nuevo a más viejo con los bits APP de recepción y envío.
- **R6**: 0B/0C/0E actualizados; 0x10/0x11 desde resultados NAK/ocupado y 0x12
  desde desbordamientos del puerto.
- **R7/R8**: la autorización de difusión es silenciosa; se comprueban el cambio
  de turno de difusión y las transacciones serie pendientes.
- **R9/M1/M5/R11**: excepciones 05/06/08/0A/0B en los hooks; FC 0 y ≥0x80
  silenciosas; filtrado por unidad serie; Busy cuando no hay hueco libre.
- **R10**: los transportes compilan con `-Werror` en CI.
- Ejemplos: cabeceras didácticas, USER SETTINGS, ASCII 7E1, notas de RAM.

## Auditoría externa "Gemini" 2026-12-03 (G7)

Cada afirmación del informe externo se reprodujo con sondas
sobre las placas el 2026-12-03.  Las sondas y la evaluación son del banco y no se publican.

- **G7-1** `PollTable` rechaza cantidades por encima del límite del protocolo y
  bloques que dan la vuelta al espacio de direcciones; la PDU de broadcast se
  dimensiona antes de escribir (el stack-buffer-overflow desaparece y la línea
  imposible se rechaza en `add()`).
- **G7-2** FC2B lectura de identificación termina con `BadFrame` en una página
  que no avanza; el timeout cubre toda la operación.
- **G7-3** `Server::setUnit()` aplica la regla serie de `begin()` (1..247) y
  devuelve `bool`; `setUnit(0)` ya no convierte un servidor serie en comodín.
- **G7-4** `Aggregator::addHolding()` rechaza la vuelta de dirección.
- **G7-5** la aceptación TCP está acotada por `task()`; una tabla llena cierra la
  conexión más vieja sin uso, como recomienda la Guía de Implementación de
  Mensajería; `setEvictIdleMs()` fija cuánto tiene que llevar callada una conexión
  para contar como sin uso (MF-32, revisada el 2026-12-12).
- **G7-6** `PollTable` guarda su propio reloj (argumento del constructor);
  desaparece el `setClock()` estático compartido.
- **G7-7/8/9** se corrige la afirmación "nunca bloquea" para el caso serie y los
  hooks heredados `onAuthorize`/`onAuthorizePeer`/`serverId` quedan documentados
  como inseguros u obsoletos (políticas por rango: `onAuthorizeRequest`).
- **G7-10** contextos del gateway dimensionados con `MODBUS_GATEWAY_PENDING`.
- **E7-1/E7-2** `begin(baud, config, rxPin, txPin)` en ESP32; línea de sondeo
  22 → 17 B en AVR (`EasyRtuMaster` en Uno 1099 → 1079 B, con `static_assert`).

## R8-1 en hardware (2026-12-05)

El receptor medía los límites de trama desde el momento en que leía cada byte, así
que un `loop()` de más de 1,5 caracteres parecía un hueco en la línea.  La sonda de
host daba 0 de 50 en cuanto el bucle tardaba 1 ms.

Confirmado en placa, no sólo en la sonda: `f411_slave_slow` es el mismo esclavo con
`delay(2)` en `loop()`, detrás de la pasarela S3.  La batería del auditor pasa
**36 de 36**, 200 peticiones directas pasan **200 de 200**, y la pasarela informa
`RTU rxF=1333 frame=0 crc=0` el 2026-12-08.

## Límites conocidos / no listo para producción

1. **Handshake TLS** contra OpenSSL no se ejecuta en CI; el servidor TLS ESP32
   no existe. `TlsPort` es experimental.
2. La extracción del rol X.509 y su enlace con `PeerInfo::role` está pendiente;
   `onAuthorizePeer` permite una política de aplicación.
3. No hay pruebas de hardware (RS-485, Ethernet, WiFi) automatizadas.
4. No hay puertos nativos ESP-IDF ni hooks de bloqueo para RTOS; ver
   `docs/PLATFORMS.md`.
5. Los ejemplos ASCII configuran 7E1; verificar que el equipo remoto use el mismo
   formato.
6. Hoja de ruta: frescura/calidad por esclavo del Aggregator (MF-24), filtro de
   funciones peligrosas en Gateway (MF-25), ejemplo de reconexión TCP (MF-26),
   ESP-IDF/RTOS nativo (MF-27) y rendimiento (MF-29/30).

No declarar TLS de producción hasta que pase el plan de `docs/TLS.md` en la
placa objetivo.
