# Estado — 5.0.0-beta.2 + correcciones auditoría 5 (pendiente re-auditoría)

Alcance completado: **RTU, ASCII y TCP** servidor/cliente, gateway y agregador,
desde ATmega328P (Nano/Uno) hasta ESP32. TLS es experimental y no forma parte
del núcleo listo para producción.

## Evidencia

| Comprobación | Resultado |
|---|---|
| Tests host | **143** (115 core/servicios + 28 transporte), ASan/UBSan |
| Ejemplos | **26/26** del script (Nano, Uno, Blue Pill, ESP32, ESP8266) |
| AVR | RTU servidor 664 B; cliente 979 B; ASCII servidor 676 B; cliente 991 B |
| Interoperabilidad | servidor POSIX + cliente Python independiente; pymodbus 3.16 |
| CI | host + presupuesto AVR + transporte + compilación estricta + ejemplos |
| **Hardware, 2026-12-05** | cuatro placas: Nano, ESP32-WROOM, ESP32-S3, STM32F411 (`docs/es/TEST_MATRIX.md`, `docs/es/BENCH.md`) |
| Esclavo RTU, medido | Nano 51/51 (8E1 por la UART de hardware) y 20/20 (8N1); WROOM 50/50 con soak de 500 |
| Pasarela, medida | S3 al F411: 0 perdidas de 4781 peticiones, `crc=0`, `frame=0`; 35-36 de 36 requisitos |
| FC03 maximo en una peticion | 125 registros y 2000 bobinas en WROOM, S3 y F411; 60 registros en el Nano (2 KB de RAM) |
| TLS, medido | cliente ESP32-WROOM contra un servidor en el PC, autenticacion mutua, MBAP sobre TLS funcionando |

## Auditoría integral 2026-12-02 (5.0.0-beta.2)

- **T1**: `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto remoto, slot
  de conexión, TLS y rol de aplicación); TCP/TLS lo rellenan. La extracción del
  rol X.509 en el servidor sigue pendiente.
- **T2/G1**: bloques de sólo lectura, `setReadOnly()` global y
  `WriteValidator` por valor; FC05/06/0F/10/16/17 rechazan con 03/04/06 antes de
  cambiar el banco (atómico).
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
  Client sólo guarda la petición. Medido en Nano: 676 B servidor RTU (antes
  1155), 979 B cliente RTU (antes 1470).

## Contraste de auditorías 2026-12-02 (auditoría 5)

El informe externo reprodujo once defectos sobre `5ad1868`. Todo el bloque A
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

## Auditoría externa "Gemini" 2026-12-03 (G7)

Cada afirmación del informe externo se reprodujo con sondas
(`audits/auditoria7-probes.cpp`); evaluación en
`audits/ModbusForAllMCUs-contraste-informe-gemini-2026-12-03.md`.

- **G7-1** `PollTable` rechaza cantidades por encima del límite del protocolo y
  bloques que dan la vuelta al espacio de direcciones; la PDU de broadcast se
  dimensiona antes de escribir (el stack-buffer-overflow desaparece y la línea
  imposible se rechaza en `add()`).
- **G7-2** FC2B lectura de identificación termina con `BadFrame` en una página
  que no avanza; el timeout cubre toda la operación.
- **G7-3** `Server::setUnit()` aplica la regla serie de `begin()` (1..247) y
  devuelve `bool`; `setUnit(0)` ya no convierte un servidor serie en comodín.
- **G7-4** `Aggregator::addHolding()` rechaza la vuelta de dirección.
- **G7-5** la aceptación TCP está acotada por `task()`; una tabla llena rechaza
  conexiones nuevas y solo desaloja a un cliente inactivo `evictIdleMs`
  (MF-32 cerrada).
- **G7-6** `PollTable` guarda su propio reloj (argumento del constructor);
  desaparece el `setClock()` estático compartido.
- **G7-7/8/9** se corrige la afirmación "nunca bloquea" para el caso serie y los
  hooks heredados `onAuthorize`/`onAuthorizePeer`/`serverId` quedan documentados
  como inseguros u obsoletos (políticas por rango: `onAuthorizeRequest`).
- **G7-10** contextos del gateway dimensionados con `MODBUS_GATEWAY_PENDING`.
- **E7-1/E7-2** `begin(baud, config, rxPin, txPin)` en ESP32; línea de sondeo
  22 → 17 B en AVR (`EasyRtuMaster` en Uno 1099 → 1079 B, con `static_assert`).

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
