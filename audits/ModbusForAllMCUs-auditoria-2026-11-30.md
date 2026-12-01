# Modbus for All MCUs — Auditoría y propuesta

- **Fecha:** 2026-11-30
- **Versión auditada:** `5.0.0-alpha.1`, rama `main`, último commit `feat(examples): add RTU/TCP server-client and four gateway examples`
- **Rol:** auditor (este documento no modifica código; las correcciones son para el editor)
- **Revisión del documento:** 3 (2026-11-30) — anexos A–E; todas las citas y las tramas de referencia verificadas contra los PDF oficiales incluidos en el repositorio (`docs/modbus/`)
- **Referencias normativas:** MODBUS Application Protocol Specification V1.1b3 (en adelante *APP*), MODBUS over Serial Line Specification and Implementation Guide V1.02 (*SL*), MODBUS Messaging on TCP/IP Implementation Guide V1.0b (*TCP*)

## 1. Veredicto

La arquitectura es buena y vale la pena conservarla: `Port` / `Server` / `Client` / `Gateway` / `Aggregator` están bien separados, el núcleo no depende de la plataforma, no hay memoria dinámica en el camino de datos y el código se lee de corrido. El CRC, el cálculo de t3.5, la validación MBAP y los límites de FC01–06, 0F, 10 y 16 son correctos.

**No está lista para publicarse ni para usarse en campo.** Hay 5 defectos críticos (un cuelgue remoto, tres escrituras fuera de buffer y un desborde de RAM en AVR), 11 desvíos de la especificación que afectan interoperabilidad, y la documentación describe una API que no es la que existe. Los 32 tests pasan, pero cubren el camino feliz: ninguno prueba límites, broadcast ni tramas de ejemplo de la especificación, y uno de ellos fija un formato de respuesta incorrecto (FC18).

## 2. Cómo se verificó

| Método | Alcance |
|---|---|
| Lectura completa | Todo `src/`, `examples/`, `test/`, `docs/`, metadatos y CI |
| Suite del proyecto | `pio test -e native` (27) y `-e native-transport` (5): **32/32 pasan** con ASan/UBSan |
| Sondas propias | 20 sondas en host contra el código sin modificar (`auditoria-probes.cpp`, adjunto). Cada hallazgo marcado **[V]** tiene una sonda que lo reproduce |
| Compilación AVR | `pio ci --board=uno` del ejemplo `RtuServer` + `avr-g++ -fstack-usage` sobre la librería |

Marcas: **[V]** verificado con ejecución · **[L]** por lectura de código, sin ejecutar · **[?]** probable, falta verificar.

No se probó en hardware real ni se compilaron los ejemplos de ESP32/STM32.

## 3. Hallazgos críticos (bloquean cualquier release)

### C1 — Bucle infinito remoto en FC 0x2B/0x0E **[V]**
`core/Pdu.cpp`, bucle `for (uint8_t id = first; id <= last; ++id)`. Con acceso individual (código 04) al objeto `0xFF`, `first = last = 255`; `id` desborda a 0 y la condición nunca es falsa. Una sola trama `2B 0E 04 FF` cuelga para siempre cualquier servidor que tenga `DeviceHooks` instalado. Sonda 4: no retorna (cortada por `alarm`).
**Corrección:** iterar con `uint16_t` o cortar con `if (id == last) break;`.

### C2 — `RtuPort` acepta tramas de 257–260 bytes y escribe fuera de `Frame::pdu` **[V]**
`transport/RtuPort.cpp`: el buffer `rx_` mide `kMaxFrame` (260, que es el máximo de TCP) y `parse()` copia `rxLen_ - 3` bytes a `pdu[253]` sin tope. SL §2.5.1 fija el ADU RTU en 256 bytes. Sonda 1: con 257 bytes entrega un PDU de 254; con 260 el `memcpy` pisa `Frame::size` (queda en 0). ASan no lo detecta porque el desborde cae dentro del mismo `struct`.
**Corrección:** constante propia `kMaxRtuAdu = 256` y descartar (contando `framingErrors`) todo lo que la supere.

### C3 — `Client::writeFileRecord` desborda con `count` 123–125 **[V]**
Valida `count <= kMaxReadWords` (125) pero la trama ocupa `9 + 2·count` bytes: el máximo que entra en 253 es **122**. Sonda 2: `size` del frame queda corrompido. En AVR (sin padding) además pisa la pila. `pdu[1] = 7 + count*2` también desborda `uint8_t`.

### C4 — `Client::readWriteHolding` desborda con `writeCount` 122–123 **[V]**
Usa `kMaxWriteWords` (123, límite de FC10). APP §6.17 fija el máximo de escritura de FC17 en **121** (0x79); con 123 la trama mide 256 bytes. `docs/PROTOCOL.md` dice 121, el código no.
**Corrección C3/C4:** constantes separadas por función (`kMaxFc17WriteWords = 121`, `kMaxFileRecordWriteWords = 122`, `kMaxFileRecordReadWords = 124`) y un único punto que verifique `size <= kMaxPdu` antes de enviar.

### C5 — En Arduino Uno la pila no entra en la RAM **[V por compilación, no en hardware]**
`examples/README.md` declara AVR soportado. Medido:

| Concepto | Bytes |
|---|---|
| RAM estática de `RtuServer` en Uno | 1469 de 2048 |
| Libre para pila | 579 |
| Marco de `Server::task()` | 541 |
| Marco de `Pdu::process()` (llamado desde el anterior) | 527 |

Se necesitan ≥1068 bytes de pila con 579 disponibles: la primera petición corrompe memoria. Causas: `Frame` (264 B) se copia por valor varias veces (`frame`, `requestCopy`, `pending_`), y `Pdu::process` reserva `words[125]` y `response[253]` temporales. `Client::submit` y `Client::task` tienen marcos de ~550 B por lo mismo.
**Corrección:** codificar/decodificar *in place* sobre el único `Frame`, eliminar `requestCopy` (pasar al callback sólo FC y dirección) y la copia `Frame copy` de `Client::task`. Hasta entonces, quitar AVR de la matriz o documentar "ATmega2560 en adelante".

## 4. Desvíos de la especificación (prioridad alta)

| ID | Dónde | Qué pasa | Qué dice la norma | Estado |
|---|---|---|---|---|
| A1 | `Pdu.cpp` FC18 | Respuesta `18 06 00 02 …`: *byte count* de 1 byte | APP §6.18: *byte count* es de **2 bytes** → `18 00 06 00 02 …`. Además, si la cola tiene >31 valores corresponde excepción 03, no truncar. El test `test_server_fifo_and_device_id` valida el formato incorrecto | **[V]** sonda 5 |
| A2 | `Pdu.cpp` FC10 y FC17 | Si falta un registro a mitad de rango, los anteriores **ya quedaron escritos** y se responde excepción 02. En FC17, si el rango de lectura es inválido, la escritura ya se hizo | APP §6.12/§6.17: validar direcciones completas antes de ejecutar. FC0F sí lo hace bien (`allPresent`) | **[V]** sondas 6, 7 |
| A3 | `Gateway.cpp` | (a) Con RTU aguas abajo, responde excepción a **toda unidad no ruteada** → colisión con los esclavos reales del mismo bus. (b) Responde a **broadcast** (`86 02`); `addRoute` rechaza la unidad 0, así que el reenvío de broadcast es código muerto. (c) Unidad sin ruta → excepción 02. (d) Sin contexto libre escribe `Result::Busy` = **0xE5** como código de excepción. (e) Excepciones 05/06/0A/0B del equipo destino se reescriben como 04 | SL §2.2: a broadcast nunca se responde; un esclavo calla ante direcciones ajenas. APP §7: sin ruta = **0x0A** *Gateway Path Unavailable*; ocupado = **0x06**. Una pasarela debe reenviar la respuesta del destino sin alterarla | **[V]** sonda 8 |
| A4 | `Gateway` + `Client` | TCP→RTU: si llegan dos peticiones seguidas, la segunda recibe excepción 04 inmediata porque el cliente RTU admite una sola transacción y no hay cola | Serializar peticiones es la función central de una pasarela TCP→serie: el bus serie admite una sola transacción a la vez (SL §2.4.1) y la guía TCP §4.4.1.2 hace responsable a la pasarela de compatibilizar ambos comportamientos. Mínimo aceptable: cola FIFO; si se llena, 0x06 | **[V]** sonda 8 |
| A5 | `Result.h`, `Client.cpp` | El código de excepción recibido se convierte con `static_cast<Result>`: excepción **0x00 → `Ok`**; 05/06/08/0A/0B → `"unknown"` y `isException()==false`; 0x10 → `NoResponse`; **0xE4 → `Timeout`** | APP §7 define 01,02,03,04,05,06,08,0A,0B. Los errores locales no deben compartir espacio numérico con los del protocolo | **[V]** sonda 9 |
| A6 | `Client.cpp` | No guarda el FC pedido. Una escritura FC10 respondida con una trama FC05 de 5 bytes se da por buena; una excepción de otro FC (`0x90` ante un FC03) se acepta. En `Raw` no se valida nada | APP §4.1 y §7: la respuesta normal repite el FC; la de excepción es FC+0x80. En escrituras, la respuesta repite dirección y cantidad/valor | **[V]** sonda 15 |
| A7 | `Client` (RTU) | Escribir a la unidad 0 queda esperando respuesta, bloquea el bus 1 s y termina en `Timeout` | SL §2.1/§2.4.1: en broadcast no hay respuesta; el maestro espera el *turnaround delay* (típ. 100–200 ms) y sigue. Sólo las funciones de escritura admiten broadcast | **[V]** sonda 10 |
| A8 | `TcpPort.h` `find()` | Identifica la conexión por **IP remota**. Con dos conexiones desde la misma IP (dos SCADA en una PC, NAT) la respuesta sale por el socket equivocado | TCP §4.4.2.5: la respuesta se devuelve por la conexión TCP memorizada en el contexto de la transacción. Usar índice de slot como `peer`, no la IP | **[V]** sonda 13 |
| A9 | `Pdu.cpp` FC08 | Sub 04 *Force Listen Only*: no responde, pero el servidor **sigue contestando** lo siguiente. Sub 0A–12 sin hooks devuelven "éxito, contador 0" (contradice "the library does not invent counters"). Sub 00 sólo acepta 2 bytes de datos | APP §6.8: en modo escucha el equipo no responde hasta sub 01 *Restart*. Sub 00 hace eco de datos de cualquier longitud. Si no se implementa, excepción 01 | **[V]** sonda 14 |
| A10 | `Pdu.cpp` FC15 | Rechaza longitudes de datos 246–251 | APP §6.15: *request data length* 0x09 a **0xFB** (251) | **[V]** sonda 11 |
| A11 | `Pdu.cpp` FC2B/0E | *Conformity level* fijo en 0x01 aunque se ofrece acceso individual; categoría *regular* cortada en objeto 0x04; *extended* no cubre 0x80–0xFF; se ignora el objeto inicial pedido; *More Follows* nunca se usa (lo que no entra se omite en silencio) | APP §6.21: básicos 0x00–0x02, regulares 0x03–0x06, extendidos 0x80–0xFF; niveles 0x81/82/83 si hay acceso individual; el *stream* arranca en el objeto pedido y pagina con *More Follows* / *Next Object Id* | **[V]** sonda 20 |

## 5. Hallazgos medios

| ID | Tema | Detalle | Estado |
|---|---|---|---|
| M1 | Orden de excepciones | `inicio + cantidad > 65536` devuelve 03; los diagramas de APP §6 lo clasifican como 02 (dirección). Tramas con FC ≥ 0x80 o FC 0 reciben respuesta en vez de ignorarse | **[V]** sonda 19 |
| M2 | `RtuPort` recepción | Si llega una trama válida con otra pendiente de consumir, se descarta sin contarla en ninguna estadística. El silencio t3.5 se mide al momento del *polling*, no del byte: con un `loop()` lento (los ejemplos de cliente tienen `delay(100)`) dos tramas se fusionan y fallan por CRC, y en AVR el buffer serie de 64 bytes se desborda con respuestas largas | **[V]** sonda 21 / **[L]** |
| M3 | `RtuPort` envío | `send()` bloquea (`flush()` + `delayMicroseconds`): ~290 ms para 256 bytes a 9600. Contradice "Every service has a `task()` method and never blocks". No se garantiza el silencio t3.5 previo a transmitir (SL §2.5.1.1) | **[L]** |
| M4 | Formato serie | Todos los ejemplos usan 8N1. SL §2.5.1 exige paridad **par por defecto** (8E1) y, sin paridad, 2 bits de stop (8N2): el carácter es siempre de 11 bits, que es lo que asume el cálculo de t3.5. El baudrate se declara dos veces (`Serial.begin` y `RtuPort`) y pueden divergir | **[L]** |
| M5 | Dirección del servidor | `Server` con `unit = 0` (valor por defecto) responde a **todas** las direcciones: correcto en TCP, peligroso en RTU. No se valida el rango 1–247 (SL §2.2) | **[L]** |
| M6 | TCP | Sin *timeout* de inactividad: 4 conexiones ociosas agotan el servidor y las nuevas se rechazan (TCP §4.2.1.1 recomienda cerrar la conexión más antigua sin uso). `TcpClientPort::connect()` es bloqueante y borra las estadísticas en cada reconexión. El recorrido siempre empieza por el slot 0 | **[L]** |
| M7 | `Aggregator` | `addHolding` devuelve `false` si el banco está lleno pero **deja el esclavo registrado** y sigue sondeando. Sólo soporta *holding*. Una lectura fallida deja el valor viejo sin ningún indicador de calidad. Ocupa 1232 bytes de RAM | **[V]** sonda 17 |
| M8 | Hooks | `serverId(uint8_t* out, uint16_t& length)` no informa la capacidad del buffer (249): el usuario puede desbordarlo. FC07 sin hooks devuelve 0, mientras `PROTOCOL.md` dice que los códigos con hook devuelven excepción 01 | **[L]** |
| M9 | `RegisterBank` | 6 bytes por registro (3× el dato) y búsqueda lineal: leer 125 registros cuesta hasta 16.000 comparaciones. `add()` puede quedar a medias si se llena | **[L]** |

## 6. Uso por humanos: API, documentación y ejemplos

Este es el objetivo declarado del proyecto y hoy es su punto más débil.

**La documentación no describe la librería real.**

- `docs/ARCHITECTURE.md` muestra código que no compila: `serial.begin(9600)`, `Client client(serial)` (falta el reloj), `readHolding(unit, addr, count, lambda, nullptr)`, `TcpClientPort tcp;`, `Gateway gateway(rtu, tcp)`, `agg.readHolding(...)` (el método es `addHolding`). Lista archivos inexistentes (`core/Types.h`, `TlsPort.h`, `Router.h`), dice que los callbacks son un `struct {ctx, fn}` y que 5.0 vive en la rama `modular/v5` (está en `main`).
- Los fragmentos del `README.md` no funcionan copiados tal cual: el servidor RTU nunca llama a `Serial.begin()`, el cliente nunca inicializa el puerto y la lectura no muestra cómo saber si llegó la respuesta.
- `docs/ERRORS.md` dice "máximo 256 bytes" en RTU (el código acepta 260, ver C2) y omite `NoResponse`.
- `examples/README.md` afirma que cada ejemplo tiene un bloque `USER SETTINGS`; ninguno lo tiene y `Aggregator.ino` trae `"SSID"`/`"PASSWORD"` incrustados.
- `library.json` y `library.properties` anuncian **TLS** en descripción y palabras clave; no existe. Declaran todas las arquitecturas, pero TCP sólo tiene alias para ESP.

**Los ejemplos no enseñan a usarla.**

- `examples/GatewayRtuToTcp/` contiene **dos sketches** (`GatewayRtuTcp.ino`, viejo, y `GatewayRtuToTcp.ino`). El IDE de Arduino concatena todos los `.ino` de la carpeta: redefinición de `rtu`, `tcp`, `setup` y `loop`. El CI no lo detecta porque compila un archivo suelto. **[L]**
- `RtuClient` y `TcpClient` leen un registro y no hacen nada con él: ni lo imprimen, ni revisan el resultado, ni usan callback. No hay ningún ejemplo con pin DE/RE, manejo de errores, estadísticas ni `DeviceHooks`.
- Probable: el IDE de Arduino no descubre la librería a partir de `#include <modbus/Modbus.h>` porque `src/` no tiene ningún encabezado en la raíz. **[?]** Verificar con `arduino-cli compile`; la solución habitual es un `src/ModbusForAllMCUs.h`.

**La API obliga a adivinar.**

- Todos los métodos del cliente devuelven `bool`: `false` significa "ocupado", "argumento inválido" o "falló el envío", indistintamente.
- `ARCHITECTURE.md` promete una cola de operaciones; en RTU no existe, hay que reintentar a mano.
- Los punteros `values` se guardan y se escriben más tarde, de forma asíncrona; no está documentado que deban seguir vivos.
- Los encabezados públicos casi no tienen comentarios (sólo 3 clases tienen una línea). No hay referencia de API, ni `CHANGELOG`, ni guía de migración desde 4.x.
- `RtuPort(stream, dePin, deDirect, baud)`: cuatro parámetros posicionales, uno de ellos un `bool` sin significado evidente en el sitio de llamada.

**Infraestructura.** CI fija `platformio==6.2.0` (2022) sobre Python `3.x` sin tope: riesgo de rotura **[?]**. `-Werror` sólo se aplica a `core/` y `services/`, no a `transport/`. `LICENSE.txt` no está en UTF-8 (el nombre "André" sale roto).

## 7. Propuesta

Orden estricto: cada fase se cierra con sus tests antes de pasar a la siguiente. Cada corrección entra con un test que **falla antes y pasa después**; las sondas adjuntas sirven de punto de partida.

### Fase 0 — Seguridad de memoria (bloqueante)
1. C1, C2, C3, C4 con sus tests de límite (valor máximo válido, máximo + 1).
2. Función única `Frame::fits(size)` usada por todos los constructores de trama del cliente.
3. C5: procesado *in place*, una sola copia de `Frame` por camino. Criterio de aceptación: `Server::task` + `Pdu::process` ≤ 350 B de pila en AVR, medido con `-fstack-usage` en CI.
4. Mientras C5 no cierre: retirar AVR de `examples/README.md`.

### Fase 1 — Conformidad con la norma
1. A1 a A11 y M1, cada uno con las **tramas de ejemplo de la propia especificación** como vector de test (están transcritas y verificadas en el Anexo D; la fuente es `docs/modbus/modbusprotocolspecification.pdf`).
2. Separar resultado local de excepción Modbus:
   ```cpp
   enum class Status : uint8_t { Ok, Exception, Timeout, Busy, BadFrame, ConnectionLost, InvalidArgument, ... };
   enum class ExceptionCode : uint8_t { IllegalFunction = 1, IllegalDataAddress = 2, IllegalDataValue = 3,
       ServerDeviceFailure = 4, Acknowledge = 5, ServerDeviceBusy = 6, MemoryParityError = 8,
       GatewayPathUnavailable = 0x0A, GatewayTargetFailedToRespond = 0x0B };
   struct Result { Status status; uint8_t exception; };   // exception: valor crudo recibido, sin filtrar
   ```
3. Cliente: guardar FC y los 4 primeros bytes de la petición; validar eco. Broadcast como operación explícita con *turnaround delay* configurable.
4. Gateway: política por tipo de puerto aguas abajo (RTU: silencio ante unidad desconocida y ante broadcast; TCP: excepción 0x0A), cola FIFO hacia el puerto serie, reenvío transparente de excepciones.
5. Decidir por escrito qué funciones opcionales se soportan. Lo que no se implemente completo (FC08/04, FC2B extendido) debe responder excepción 01, no aparentar soporte.
6. Publicar `docs/CONFORMANCE.md`: tabla función × sección de la norma × test que la cubre × desvíos conocidos.

### Fase 2 — API para humanos
1. Configuración con nombres en lugar de posicionales:
   ```cpp
   modbus::RtuConfig cfg;
   cfg.baud = 9600;
   cfg.format = modbus::SerialFormat::E81;   // valor por defecto de la norma
   cfg.dePin = 4;
   modbus::RtuPort port(Serial1, cfg);       // t3.5 se deriva de cfg; un solo lugar para el baudrate
   ```
2. Métodos del cliente que devuelvan `Status` (motivo del rechazo) en vez de `bool`.
3. Servidor RTU: dirección obligatoria y validada 1–247; "aceptar cualquiera" sólo como opción explícita para TCP.
4. `RegisterBank` por bloques contiguos que apunten a arreglos del usuario (`bank.mapHolding(0, valores, 16)`): 2 bytes por registro, acceso directo, y el usuario lee sus propias variables.
5. Capacidad explícita en todos los hooks que reciben buffer.
6. Encabezado raíz `src/ModbusForAllMCUs.h` y comentario de documentación en cada método público: qué hace, unidades, límites, qué devuelve y cuándo.

### Fase 3 — Documentación y ejemplos
1. Reescribir `ARCHITECTURE.md` y `README.md` a partir del código real. Regla: **todo bloque de código de la documentación se compila en CI**.
2. Ejemplos autocontenidos con bloque `USER SETTINGS`, salida por `Serial` de valor leído y de error con `toString()`, y un ejemplo de cada cosa: DE/RE, callback, estadísticas, `DeviceHooks`. Borrar `GatewayRtuTcp.ino`.
3. Guía corta "Modbus en 10 minutos": direcciones base 0 frente a la numeración 4xxxx, 8E1, terminación y polarización RS-485, qué significa cada excepción.
4. Sacar TLS de los metadatos hasta que exista. Matriz de plataformas con lo realmente compilado y lo realmente probado en hardware, por separado.
5. `CHANGELOG.md` y sección "Limitaciones conocidas".

### Fase 4 — Pruebas
1. Tests de transporte ya listados como pendientes en `TEST_MATRIX.md` (ruido, 256 bytes, broadcast, PDU partido, desconexión).
2. *Fuzzing* de `Pdu::process` y `RtuPort::task` con libFuzzer + ASan (C1 habría aparecido en segundos); para desbordes dentro del `struct` como C2–C4, agregar aserciones de `size <= kMaxPdu` que el fuzzer pueda disparar.
3. CI: `arduino-cli compile` de cada carpeta de ejemplo completa, `-Werror` también en `transport/`, presupuesto de pila AVR, versión de PlatformIO actualizada.
4. Prueba de interoperabilidad contra una implementación de referencia independiente (por ejemplo `pymodbus` o `libmodbus` como maestro y como esclavo).
5. Lista de verificación basada en `docs/modbus/tcpconformancetestspecv3.0.pdf`: para FC 1, 2, 3, 4, 5, 6, 8, 15, 16 y 23, un test de primera dirección, última dirección, bloque máximo y excepción correcta ante cantidad o dirección inválida, con *Unit Identifier* 255.

## 8. Notas para el editor

- Los números de línea de este informe corresponden al commit auditado; ubicar por nombre de función.
- No "arreglar" los tests existentes para que pasen: `test_server_fifo_and_device_id` debe cambiar porque hoy valida un formato incorrecto (A1).
- A3 y A4 cambian el comportamiento observable del gateway; `docs/ERRORS.md` y `examples/README.md` documentan el comportamiento actual (02 ante unidad desconocida) y deben actualizarse en el mismo commit.
- Al terminar cada fase, pedir re-auditoría con el diff; las sondas se volverán a ejecutar.

---

# Anexos para el editor

## Anexo A — Referencias normativas verificadas

Las secciones citadas en este informe se contrastaron el 2026-11-30 con los PDF oficiales que el repositorio ya incluye en `docs/modbus/` (texto extraído con `pdftotext`). Todas las citas del cuerpo del informe quedaron confirmadas; se precisaron tres de la guía TCP (A4, A8, M6). **El editor debe usar esos PDF locales como fuente de verdad**; no hace falta acceso a internet. La carpeta ya trae `modbus-eula.txt`, que la licencia exige para redistribuirlos.

| Documento | Abrev. | Archivo en el repositorio |
|---|---|---|
| MODBUS Application Protocol Specification V1.1b3 (26-abr-2012) | APP | `docs/modbus/modbusprotocolspecification.pdf` |
| MODBUS over Serial Line Specification and Implementation Guide V1.02 | SL | `docs/modbus/modbusoverserial.pdf` |
| MODBUS Messaging on TCP/IP Implementation Guide V1.0b | TCP | `docs/modbus/messagingimplementationguide.pdf` |
| Conformance Test Specification for Modbus TCP V3.0 (15-dic-2009) | CONF | `docs/modbus/tcpconformancetestspecv3.0.pdf` |

No se usaron `modbusoverseriallegacy.pdf` (obsoleto, sólo para equipos heredados), `modbussecurityprotocol.pdf` (TLS, fuera del alcance actual) ni `semi-standard.pdf`.

| Tema | Sección | Qué establece |
|---|---|---|
| FC01…FC06 | APP §6.1–§6.6 | Una sección por función, en orden |
| FC07, FC08 | APP §6.7, §6.8 | Sólo línea serie |
| FC0B, FC0C | APP §6.9, §6.10 | Sólo línea serie |
| FC0F, FC10, FC11 | APP §6.11, §6.12, §6.13 | FC10: 1–123 registros |
| FC14, FC15 | APP §6.14, §6.15 | FC14 *byte count* 0x07–0xF5; FC15 *request data length* 0x09–0xFB |
| FC16, FC17 | APP §6.16, §6.17 | FC17: leer 1–125, escribir 1–121 |
| FC18 | APP §6.18 | *Byte count* de 2 bytes; *FIFO count* ≤ 31, si no excepción 03 |
| FC2B, FC2B/0E | APP §6.19, §6.21 | Básicos 0x00–0x02 (obligatorios), regulares 0x03–0x06 (0x07–0x7F reservados), extendidos 0x80–0xFF. Conformidad 0x01/02/03 (sólo *stream*) o 0x81/82/83 (*stream* + individual). Objeto inexistente: en *stream* se reinicia desde el objeto 0; en acceso individual, excepción 02 |
| Excepciones | APP §7 | 01, 02, 03, 04, 05, 06, 08, 0A, 0B. Todo código de función válido tiene el bit alto en 0 (< 0x80); la excepción es exactamente FC + 0x80 |
| Archivos (FC14/FC15) | APP §6.14, §6.15 | Número de archivo 0x0001–0xFFFF; número de registro 0x0000–0x270F |
| Report Server ID | APP §6.13 | Orden de la respuesta: *Server ID*, *Run Indicator Status* (0x00/0xFF), *Additional Data* |
| Dirección + cantidad fuera de rango | APP §6 (diagramas de estado) | Excepción 02 |
| Maestro/esclavo, broadcast | SL §2.1 | No se responde a broadcast; los broadcast son comandos de escritura |
| Direcciones | SL §2.2 | 0 = broadcast, 1–247 esclavos, 248–255 reservadas |
| Diagrama del maestro | SL §2.4.1 | *Turnaround delay* típico 100–200 ms; *timeout* de respuesta típico 1 s a varios segundos a 9600 bps |
| Diagrama del esclavo | SL §2.4.2 | Trama no dirigida al esclavo → vuelve a reposo sin responder |
| Modo RTU | SL §2.5.1 | 11 bits por carácter; paridad par por defecto; sin paridad se requieren 2 bits de stop; trama máxima 256 bytes |
| Entramado RTU | SL §2.5.1.1 | t3.5 entre tramas, t1.5 dentro de la trama; sobre 19200 bps: 750 µs y 1,750 ms fijos |
| Cabecera MBAP | TCP §3.1.3 | 7 bytes, big-endian, protocolo 0, longitud = unit id + PDU, puerto 502 |
| Gestión de conexiones | TCP §4.2.1.1 | Al agotar conexiones se recomienda cerrar la más antigua sin uso |
| Unit Identifier | TCP §4.4.1.2 | Equipo directo en TCP: 0xFF (0 también aceptado). Tras una pasarela: 1–247, 0 = broadcast. La pasarela debe compatibilizar "varias peticiones en TCP" con "una a la vez en serie" |
| Confirmación en el cliente | TCP §4.4.1.3 | La respuesta se asocia por *Transaction Identifier*; si no hay transacción pendiente, se descarta |
| Protocolo distinto de 0 | TCP §4.4.2.2 | La indicación se descarta |
| Criterios de conformidad | CONF §6, §9 | El cliente de prueba usa *Unit Identifier* 255 por defecto. Se prueban FC 1, 2, 3, 4, 5, 6, 8, 15, 16 y 23: primera dirección, última dirección, bloque máximo, y excepción correcta ante cantidad o dirección inválida. En FC08, un sub-código no soportado debe devolver excepción |
| Construcción de la respuesta | TCP §4.4.2.5 | Se devuelve por la conexión TCP memorizada en el contexto de la transacción. 0A = ruta de pasarela no disponible; 0B = el destino no respondió, la genera la pasarela |

## Anexo B — Sondas: salida actual y salida esperada

Compilar desde la raíz del repositorio:

```bash
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs audits/auditoria-probes.cpp \
    src/modbus/core/*.cpp src/modbus/services/*.cpp src/modbus/transport/RtuPort.cpp -o probes
./probes <n>
```

Las sondas imprimen, no afirman: al corregir cada hallazgo hay que convertir la sonda en un test Unity con aserciones. Si la corrección cambia una firma de la API, la sonda debe adaptarse (no es evidencia de regresión).

| Sonda | Hallazgo | Salida actual (commit auditado) | Salida esperada tras la corrección |
|---|---|---|---|
| 0 | C5 (contexto) | `sizeof Frame=268 RegisterBank=770 RtuPort=600 Client=568 Gateway=688 Aggregator=1232 Server=64` (host de 64 bits) | Informativa |
| 1 256 | C2 (control) | `accepted=1 pduSize=253` | Igual |
| 1 257 | C2 | `accepted=1 pduSize=254` | `accepted=0`, `framingErrors` incrementado |
| 1 260 | C2 | `accepted=1 pduSize=0` (campo `size` pisado) | `accepted=0` |
| 2 | C3 | `writeFileRecord(count=125) ok=1 size=0` | `ok=0`, nada enviado. Con `count=122`: aceptado, `size=253` |
| 3 | C4 | `readWriteHolding(writeCount=123) ok=1 size=0` | `ok=0`. Con `writeCount=121`: aceptado, `size=252` |
| 4 | C1 | No retorna (termina por `alarm`, código de salida 142) | Retorna con excepción `AB 02` |
| 5 | A1 | `18 06 00 02 01 B8 12 84` | `18 00 06 00 02 01 B8 12 84` |
| 6 | A2 | `90 02` y `h0=AAAA h1=BBBB` | `90 02` y `h0=1111 h1=1111` |
| 7 | A2 | `97 02` y `h0=ABCD` | `97 02` y `h0=1111` |
| 8, línea 1 | A3a/c | RTU, unidad 9 sin ruta: 1 respuesta `83 02` | 0 respuestas. Con puerto TCP aguas abajo: `83 0A` |
| 8, línea 2 | A3b | Broadcast: 1 respuesta `86 02`, 0 reenvíos | 0 respuestas; reenviado aguas arriba si hay ruta de broadcast configurada |
| 8, línea 3 | A3d | 6 peticiones TCP: 2 respuestas inmediatas `83 E5` | Ningún código fuera de APP §7; si la cola se llena, `83 06` |
| 8, línea 4 | A4 | TCP→RTU, 2 peticiones: 1 enviada, 1 respuesta inmediata `83 04` | 1 enviada, 0 respuestas inmediatas; la segunda sale al completarse la primera |
| 8, línea 5 | A3e | Excepción 06 del destino llega como `83 04` | `83 06` |
| 9 | A5 | `0x00→"ok"`, `0x05/06/0A/0B→"unknown"`, `0x10→"no response"`, `0x11→"bad frame"`, `0xE4→"timeout"`; `isException=0` en todos | Todos se informan como excepción con el código crudo; 05/06/0A/0B con nombre; ninguno se confunde con `Ok` ni con un error local |
| 10 | A7 | `accepted=1`, siguiente petición rechazada, resultado `"timeout"` | Resultado correcto sin esperar respuesta; nueva petición admitida tras el *turnaround delay* |
| 11 | A10 | `95 03` | Eco de la petición (`15 FB 06 00 04 00 07 00 7A …`, 253 bytes) |
| 13 | A8 | `bytes answered on A=11, on B=0` | `A=0, B=11` |
| 14, línea 1 | A9 | Tras FC08/04, respuestas a FC03 = 1 | 0 (y vuelve a responder tras FC08/01), o bien FC08/04 responde `88 01` si se decide no soportarlo |
| 14, línea 2 | A9 | FC08/0C sin hooks: `08 00 0C 00 00` | `88 01`, o el contador real tomado de `PortStats` |
| 14, línea 3 | A9 | FC08/00 con 4 bytes: `88 03` | Eco `08 00 00 12 34 56 78` |
| 15 | A6 | FC10 respondido con trama FC05 → `"ok"`; FC03 respondido con `90 02` → `"illegal data address"` | Ambos → `BadFrame` |
| 16 | CRC (control) | `01 03 00 00 00 01 84 0A` | Igual |
| 17 | M7 | `returned 0, but polls sent anyway=1` | `returned 0`, `polls=0` |
| 19 | M1 | `83 03` y, para FC 0x83, `83 01` | `83 02`; la trama con FC ≥ 0x80 no recibe respuesta |
| 20 | A11 | `conformity=01 objects=5`; básico desde objeto 02 devuelve primero el 00 | Conformidad coherente con lo soportado (0x82 si regular + individual); regular llega hasta 0x06; básico desde 02 devuelve sólo el 02 |
| 21 | M2 | `delivered=1 rxFrames=1 framingErrors=0` | La trama perdida queda contada en una estadística (p. ej. `overruns=1`) o se entrega (cola de 2) |

## Anexo C — Corrección concreta y criterio de cierre por hallazgo

Criterio común a todos: test nuevo que falla antes y pasa después, `pio test -e native` y `-e native-transport` en verde con ASan/UBSan, y la documentación afectada actualizada en el mismo commit.

### Críticos

| ID | Corrección | Cerrado cuando |
|---|---|---|
| C1 | Contador `uint16_t` en el bucle de objetos de FC2B | Test con `2B 0E 04 FF` retorna `AB 02`; test con objeto 0xFF existente lo devuelve |
| C2 | `kMaxRtuAdu = 256`; `rx_` de ese tamaño; al superarlo, descartar hasta el próximo silencio t3.5 y contar `framingErrors` | Tests con 256 (aceptada), 257 y 300 bytes (descartadas, 1 error de entramado cada una) |
| C3 | Límite 122 en `writeFileRecord`, 124 en `readFileRecord`; mismos límites en el servidor | Tests de máximo válido y máximo + 1, cliente y servidor |
| C4 | Límite 121 en `readWriteHolding` y en el servidor (constante propia, no `kMaxWriteWords`) | Tests de 121 (aceptado, `size == 252`) y 122 (rechazado) |
| C5 | Ver §3. Un único `Frame` por camino; sin arreglos temporales grandes en `Pdu::process` | CI falla si `Server::task` + `Pdu::process` superan 350 B de pila en AVR (`-fstack-usage`); `RtuServer` en Uno con ≥ 600 B libres después de restar esa pila |

### Desvíos de la norma

| ID | Corrección | Cerrado cuando |
|---|---|---|
| A1 | Respuesta FC18: `byte count` de 2 bytes (= 2 + 2·N), luego `FIFO count`, luego valores. Si el hook informa más de 31: excepción 03 | Vector D-18 del Anexo D; test con 32 valores → `98 03`. Corregir `test_server_fifo_and_device_id` |
| A2 | En FC10: `allPresent` antes de escribir. En FC17: validar ambos rangos antes de escribir | Sondas 6 y 7 como tests: el banco no cambia cuando hay excepción |
| A3 | (a)(b) El `Gateway` necesita saber si el puerto aguas abajo es serie; proponer `virtual bool Port::isSerialLine() const`. Serie: silencio ante unidad sin ruta y ante broadcast. TCP: `0A`. (c) Permitir ruta para unidad 0 (broadcast) de forma explícita. (d) `sendException` sólo acepta códigos de APP §7. (e) Si la respuesta del destino es una excepción, reenviar su PDU sin modificar | Sonda 8 completa como tests, en variante RTU y TCP |
| A4 | Cola FIFO de peticiones en el `Gateway` (tamaño `MODBUS_MAX_PENDING`); despachar la siguiente al completarse la anterior; si se llena, `06` | Test: N peticiones TCP simultáneas hacia RTU se atienden todas, en orden, cada una con su *transaction id*; la N+1 con cola llena recibe `06` |
| A5 | Separar `Status` y código de excepción (ver Fase 1, punto 2). Eliminar todo `static_cast<Result>` sobre bytes recibidos | Sonda 9 como test parametrizado sobre los 256 códigos posibles: ninguno produce `Ok` ni un error local |
| A6 | Guardar en `Pending` el FC y los 4 bytes siguientes de la petición. Respuesta normal: FC igual. Excepción: FC == pedido + 0x80. Escrituras (05, 06, 0F, 10): eco de dirección y valor/cantidad. 16: eco completo. En `Raw`: al menos el FC | Sonda 15 como test, más un test por función de escritura con eco alterado → `BadFrame` |
| A7 | En puertos serie, unidad 0: enviar, no crear espera de respuesta, bloquear nuevas peticiones durante `turnaroundMs` (por defecto 100) y completar con éxito. Rechazar lecturas a unidad 0 con `InvalidArgument`. En TCP la unidad 0 es una dirección normal | Sonda 10 como test con reloj simulado |
| A8 | `Frame::peer` pasa a ser un identificador de conexión opaco (índice de slot + contador de generación), no la IP | Sonda 13 como test; test de que una respuesta a una conexión ya cerrada se descarta y no va a quien reutilizó el slot |
| A9 | Decisión explícita. Opción mínima: FC08 sólo sub 00 (eco de N×2 bytes) y excepción 01 para el resto. Opción completa: estado *listen only* en `Server`, salida con sub 01, contadores 0B–12 tomados de `PortStats`/`ServerStats` | Sonda 14 como test según la opción elegida; `PROTOCOL.md` refleja la decisión |
| A10 | Límite superior 251 (0xFB) en FC15 | Sonda 11 como test (251 aceptado, 252 → `95 03`); vector D-15 |
| A11 | Decisión explícita. Opción recomendada: soportar básico + regular + individual, conformidad 0x82; *stream* desde el objeto pedido (si no existe, desde 0); paginar con *More Follows* = 0xFF y *Next Object Id* cuando no entra; código 03 → excepción 03 mientras no haya objetos extendidos | Sonda 20 como test; test de paginación con objetos que no entran en un PDU |

### Medios

| ID | Corrección | Cerrado cuando |
|---|---|---|
| M1 | Rango inválido → 02. `Server` ignora tramas con FC 0 o FC ≥ 0x80 (contar en `ignored`) | Sonda 19 como test |
| M2 | Contador `overruns` en `PortStats`; documentar la frecuencia mínima de `task()` por baudrate; quitar `delay()` de los ejemplos | Sonda 21 como test; ejemplos sin `delay()` en `loop()` |
| M3 | Corregir la afirmación "never blocks" en `ARCHITECTURE.md` con el tiempo real de bloqueo de `send()`; registrar `lastActivityUs_` también al transmitir y esperar t3.5 antes del siguiente envío | Test: dos `send()` consecutivos respetan t3.5 con reloj simulado |
| M4 | Ejemplos en `SERIAL_8E1` con comentario sobre 8N2 y sobre equipos 8N1 no conformes; t3.5 derivado de un único punto de configuración | Revisión de ejemplos; `README` explica el formato |
| M5 | Constructor de `Server` sin valor por defecto para la unidad; validar 1–247 en puertos serie; constante con nombre (`modbus::kAnyUnit`) para TCP | Test: servidor serie con unidad 0 o 248 es rechazado en `begin()` |
| M6 | *Timeout* de inactividad configurable; al llenarse, cerrar la conexión más antigua sin uso; recorrido rotativo de slots; no borrar estadísticas en `connect()` | Tests con sockets simulados: 5ª conexión desplaza a la más antigua; contadores sobreviven a una reconexión |
| M7 | `addHolding` no deja el esclavo registrado si falla; registro de estado por esclavo (último resultado y antigüedad) accesible desde la aplicación | Sonda 17 como test; test de lectura fallida visible en el estado |
| M8 | `serverId(uint8_t* out, uint16_t capacity, uint16_t& length)`; corregir `PROTOCOL.md` sobre FC07 | Test con hook que intenta exceder la capacidad |
| M9 | Ver Fase 2, punto 4 (bloques contiguos). `add()` atómico mientras tanto | Test: `add()` que no entra completo no agrega nada |

## Anexo D — Tramas de referencia de la norma

PDU en hexadecimal, sin dirección ni CRC, tomadas de los ejemplos de APP §6 y §7. **Las 17 tramas tomadas de la norma fueron cotejadas byte a byte con `docs/modbus/modbusprotocolspecification.pdf`** el 2026-11-30 (la columna «Pág.» indica la página del PDF); la referencia de CRC se comprobó con la sonda 16. Para reproducirlas, el banco debe contener los valores que el ejemplo de la norma supone.

| ID | FC | Petición | Respuesta | Pág. | Nota |
|---|---|---|---|---|---|
| D-01 | 01 | `01 00 13 00 13` | `01 03 CD 6B 05` | 12 | 19 bobinas desde la 20 (dirección 0x13) |
| D-02 | 02 | `02 00 C4 00 16` | `02 03 AC DB 35` | 13 | 22 entradas desde la 197 |
| D-03 | 03 | `03 00 6B 00 03` | `03 06 02 2B 00 00 00 64` | 15 | Registros 108–110 |
| D-04 | 04 | `04 00 08 00 01` | `04 02 00 0A` | 16 | Registro de entrada 9 |
| D-05 | 05 | `05 00 AC FF 00` | Eco | 18 | Bobina 173 a ON |
| D-06 | 06 | `06 00 01 00 03` | Eco | 19 | Registro 2 = 0x0003 |
| D-07 | 07 | `07` | `07 6D` | 20 | |
| D-08 | 08 | `08 00 00 A5 37` | Eco | 24 | Sub 00 |
| D-0F | 0F | `0F 00 13 00 0A 02 CD 01` | `0F 00 13 00 0A` | 29 | 10 bobinas desde la 20 |
| D-10 | 10 | `10 00 01 00 02 04 00 0A 01 02` | `10 00 01 00 02` | 30 | |
| D-14 | 14 | `14 0E 06 00 04 00 01 00 02 06 00 03 00 09 00 02` | `14 0C 05 06 0D FE 00 20 05 06 33 CD 00 40` | 33 | Dos sub-peticiones |
| D-15 | 15 | `15 0D 06 00 04 00 07 00 03 06 AF 04 BE 10 0D` | Eco | 35 | |
| D-16 | 16 | `16 00 04 00 F2 00 25` | Eco | 37 | Valor previo 0x12 → resultado 0x17 |
| D-17 | 17 | `17 00 03 00 06 00 0E 00 03 06 00 FF 00 FF 00 FF` | `17 0C 00 FE 0A CD 00 01 00 03 00 0D 00 FF` | 38 | |
| D-18 | 18 | `18 04 DE` | `18 00 06 00 02 01 B8 12 84` | 40 | |
| D-2B | 2B/0E | `2B 0E 01 00` | `2B 0E 01 01 00 00 03` + objetos 00, 01, 02 | 45 | Cada objeto: id, longitud, texto. La misma página trae el ejemplo paginado (*More Follows* = FF, *Next Object Id* = 02), útil para A11. El ejemplo impreso del objeto 01 declara longitud 0x0D con un texto de 15 caracteres; usar textos propios |
| D-EX | 01 | `01 04 A1 00 01` | `81 02` | 47 | Dirección inexistente |
| D-CRC | RTU | `01 03 00 00 00 01` | CRC `84 0A` (byte bajo primero) | — | Verificado con la sonda 16 |

## Anexo E — Observaciones adicionales

No estaban en la primera revisión del informe. Todas son **[L]** (lectura de código, sin sonda). Prioridad media-baja salvo N1.

| ID | Dónde | Observación | Corrección sugerida |
|---|---|---|---|
| N1 | `Client` sobre RTU | Una respuesta tardía de una petición ya vencida por *timeout* se acepta como respuesta de la petición siguiente al mismo esclavo si coinciden función y cantidad (los datos pueden ser de otra dirección). La norma no da identificador de transacción en serie | Vaciar el buffer de recepción del puerto antes de cada envío (`Port::discardInput()`); A6 reduce el riesgo; documentar la limitación |
| N2 | `Client::match` (TCP) | Asocia por *transaction id* pero no comprueba que el *unit id* de la respuesta coincida con el pedido | Comparar también la unidad; si difiere, `BadFrame` |
| N3 | `Pdu.cpp` FC14/FC15 | No valida número de archivo (1–0xFFFF) ni de registro (0–0x270F, APP §6.14/§6.15); lo delega en el hook sin documentarlo | Validar en la librería → excepción 02, o documentar la obligación en `DeviceHooks` |
| N4 | `Pdu.cpp` FC08 | Sub 01 (*Restart Communications Option*) sólo hace eco; no reinicia contadores ni sale de *listen only*. Los sub 0A–12 no validan que el campo de datos sea 0x0000 | Resolver junto con A9 |
| N5 | `Client::submit` | Si el envío falla, el callback se invoca **dentro** de la propia llamada (`readHolding` aún no retornó) y además devuelve `false`: el usuario recibe el error dos veces y en orden inesperado | Elegir una sola vía: devolver el motivo y no llamar al callback, o diferir el callback a `task()` |
| N6 | `Client` | *Timeout* único por cliente; no se puede ajustar por petición ni por esclavo (equipos lentos detrás de una pasarela) | Parámetro opcional por petición o por unidad |
| N7 | `Pdu.cpp` FC11 | El indicador de marcha (0xFF) se coloca **después** de todos los datos del hook. APP §6.13 muestra *Server ID*, luego *Run Indicator*, luego datos adicionales; el contenido es específico del equipo | Que el hook entregue por separado identificador, estado de marcha y datos adicionales |
| N8 | `TcpServerPort::accept` | `new CLIENT` por conexión contradice la regla "no `new` per frame / almacenamiento fijo" de `ARCHITECTURE.md` y fragmenta el *heap* en equipos chicos | Arreglo fijo de `CLIENT` por valor con bandera de uso |
| N9 | `RtuPort` | `lastByteUs_` no se inicializa en el constructor (hoy no se lee antes de escribirse; es frágil ante cambios) | Inicializar en `begin()` |
| N11 | `Server` sobre TCP | El cliente de la prueba oficial de conformidad usa *Unit Identifier* 255 por defecto (CONF §6) y la guía TCP §4.4.1.2 indica 0xFF para equipos conectados directamente. Un `Server` TCP configurado con una unidad concreta ignora esas peticiones en silencio y no pasaría la prueba | En TCP, aceptar siempre 0xFF y 0 además de la unidad configurada, o documentar que en TCP debe usarse `kAnyUnit` (ver M5) |
| N10 | `Server` | El callback `onError` recibe una copia completa del `Frame` de la petición (264 B de pila sólo para eso, ver C5) | Pasar unidad, FC y dirección |
