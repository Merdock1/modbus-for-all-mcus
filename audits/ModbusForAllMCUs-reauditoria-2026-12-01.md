# Modbus for All MCUs — Re-auditoría tras las modificaciones del editor

- **Fecha:** 2026-12-01
- **Estado auditado:** rama `main`, último commit `docs: core release-candidate status and audit closure` (22 commits desde la auditoría del 2026-11-30)
- **Documentos previos:** `audits/ModbusForAllMCUs-auditoria-2026-11-30.md` (rev. 3) y `audits/ModbusForAllMCUs-requisitos-y-plan-2026-11-30.md`
- **Fuente normativa:** PDF de `docs/modbus/` (mismas abreviaturas: APP, SL, TCP, SEC, CONF)

## 1. Veredicto

**Avance real y grande, pero el "cierre de auditoría" y el estado "release candidate" que declara `docs/STATUS.md` no se aceptan.**

Lo bueno, verificado con ejecución: los 5 críticos originales están corregidos, 20 de los 36 hallazgos previos quedan cerrados, no se eliminó ni debilitó ningún test anterior, y la suite pasó de 32 a 59 tests en verde con ASan/UBSan.

Lo que impide cerrar:

1. **Dos defectos críticos nuevos**, ambos en el transporte ASCII recién agregado y de la misma clase que C2 y C5 (R1, R2).
2. **Tres funciones marcadas como corregidas o implementadas no cumplen la norma**: modo escucha, contadores de diagnóstico y FC0B/FC0C (A9), más el cambio de delimitador ASCII (R3), que deja sordo al servidor ante una petición conforme.
3. **`STATUS.md` declara "A1–A11: fixed"**; A9 no lo está, y A7 y A11 lo están a medias.
4. **Documentación:** el español es un resumen (entre 11 % y 38 % del tamaño de cada archivo en inglés), `ARCHITECTURE.md` sigue describiendo una API inexistente y el registro de cambios se contradice a sí mismo.
5. **Proceso:** el plan pedía fases en orden con cierre del auditor entre una y otra. Se hizo todo de una vez (fases 0 a 5 en unas tres horas y media) y el editor se auto-declaró el cierre.

## 2. Cómo se verificó

| Método | Resultado |
|---|---|
| Suite del proyecto | `pio test -e native`: 47/47. `pio test -e native-transport`: 12/12. Total **59/59** |
| Tests previos | Los 32 nombres anteriores siguen presentes; 27 nuevos |
| Sondas de la auditoría anterior | Re-ejecutadas contra el código nuevo (20 sondas) |
| Sondas nuevas | 9 (números 30–38) para lo agregado; fuente en `audits/reauditoria-probes.cpp` |
| `scripts/avr_budget.sh` | Ejecutado: servidor 1350 B estáticos, cliente 1564 B, marco `Pdu::process` 273 B. Coincide con `STATUS.md` |
| Ejemplos en Uno | `pio ci --board=uno` de `RtuServer`, `RtuClient`, `AsciiServer`, `AsciiClient` |
| Compilación estricta | `-Werror` sobre `core/`, `services/` y `transport/` |
| `scripts/interop_test.sh` | Ejecutado: `INTEROP OK` |
| Lectura | Diff completo de `src/`; documentación, ejemplos, CI y registro de cambios |

**No verificado:** compilación de ejemplos ESP32, ESP8266 y STM32 (incluidos los de TLS); nada en hardware; ningún *handshake* TLS. Lo que se diga de TLS es por lectura de código.

Marcas: **[V]** verificado con ejecución · **[L]** lectura de código.

## 3. Estado de los 36 hallazgos anteriores

| ID | Estado | Evidencia y observaciones |
|---|---|---|
| C1 | **Cerrado** [V] | Sonda 4 retorna con excepción 02 |
| C2 | **Cerrado** [V] | Sonda 1: 256 aceptada; 257 y 260 rechazadas |
| C3 | **Cerrado** [V] | Sonda 2: `count=125` rechazado. Límites 124/122 |
| C4 | **Cerrado** [V] | Sonda 3: `writeCount=123` rechazado. Límite 121 en cliente y servidor |
| C5 | **Cerrado para RTU** [V] | `RtuServer` en Uno: 1354 B estáticos, 694 libres, cadena de pila ≈ 310 B. Se logró con 32 registros por defecto y *file records* desactivados en ATmega328P. **Reabierto por ASCII: ver R2** |
| A1 | **Cerrado** [V] | Sonda 5: `18 00 06 00 02 01 B8 12 84`, idéntico al vector de la norma |
| A2 | **Cerrado** [V] | Sondas 6 y 7: el banco no cambia ante excepción |
| A3 | **Cerrado** [V] | Sonda 8: silencio en serie, 0A en TCP, broadcast sin respuesta, excepción 06 reenviada intacta |
| A4 | **Cerrado** [V] | Sonda 8: la segunda petición se encola. Observación: lo encolado no tiene *timeout* propio |
| A5 | **Cerrado** [V] | Sonda 9: todo código recibido da `ExceptionReceived` + `lastException()`. Observación: ver R9 |
| A6 | **Cerrado** [V] | Sonda 15: ambos casos dan `BadFrame` |
| A7 | **Parcial** [V] | El broadcast ya no espera respuesta. Falta: ver R8 |
| A8 | **Cerrado** [V] | Sonda 13: la respuesta sale por la conexión correcta |
| A9 | **No cerrado** [V] | Declarado "fixed". Ver R4, R5 y R6 |
| A10 | **Cerrado** [V] | Sonda 11: longitud 0xFB aceptada, eco correcto |
| A11 | **Parcial** [V] | Hecho: objeto inicial y paginación. Falta: nivel de conformidad fijo en 0x81; categoría regular sigue cortada en 0x04 (la norma llega a 0x06); el acceso *stream* extendido nunca devuelve objetos 0x80–0xFF (sonda 36). La decisión del propietario fue "completo" |
| M1 | **Parcial** [V] | Rango inválido → 02. Las tramas con FC 0 o ≥ 0x80 siguen recibiendo respuesta (sonda 38) |
| M2 | **Parcial** [V] | La trama perdida ahora se cuenta. Sin cambios: medición de t3.5 en el *polling*, `delay(100)` en ejemplos, t1.5 |
| M3 | **Abierto** [L] | `send()` sigue bloqueando; `ARCHITECTURE.md` sigue diciendo "never blocks" |
| M4 | **Abierto** [L] | Todos los ejemplos siguen en `SERIAL_8N1`. Agravado: los ejemplos ASCII también, y SL §2.5.2 exige 7 bits de datos en ASCII |
| M5 | **Abierto** [V] | Sonda 38: un `Server` serie con unidad por defecto responde a la unidad 77. Se agregó la constante `kAnyUnit` pero no la validación |
| M6 | **Cerrado** [L + test del editor] | *Timeout* de inactividad opcional y reemplazo de la conexión más antigua. Observación: la comparación de antigüedad no contempla el desborde de `millis()` |
| M7 | **Cerrado** [V] | Sonda 17. Sigue sólo *holding* y sin indicador de calidad (queda como faltante de RQ-2) |
| M8 | **Abierto** [L] | `serverId` sigue sin capacidad; FC07 sin hooks sigue devolviendo 0 |
| M9 | **Abierto** | Depende de la decisión D-2. Mitigado en AVR bajando a 32 registros |
| N1 | **Abierto** [L] | Respuesta tardía en RTU |
| N2 | **Cerrado** [L] | `match()` compara la unidad |
| N3 | **Abierto** [L] | FC14/15 no valida archivo ni registro |
| N4 | **Parcial** [L] | Sub 01 ahora sale del modo escucha y limpia contadores; no limpia el contador de eventos ni, con `FF 00`, el registro de eventos |
| N5 | **Abierto** [L] | El callback sigue invocándose dentro de `submit()` además de devolver 0 |
| N6 | **Abierto** [L] | *Timeout* único |
| N7 | **Abierto** [L] | Orden de campos de FC11 |
| N8 | **Cerrado** [L] | Arreglo fijo de conexiones |
| N9 | **Cerrado** [L] | `lastByteUs_` inicializado |
| N10 | **Cerrado** [L] | `onError` recibe `RequestInfo` |
| N11 | **Cerrado** [L + test del editor] | El servidor TCP acepta la unidad 0xFF |

**Resumen:** 20 cerrados · 5 parciales (A7, A11, M1, M2, N4) · 1 declarado cerrado que no lo está (A9) · 10 abiertos.

## 4. Hallazgos nuevos

### Críticos

**R1 — `AsciiPort` acepta un PDU de 254 bytes y escribe fuera de `Frame::pdu` [V].** `AsciiPort::parse()` admite hasta 256 bytes decodificados; descontando dirección y LRC quedan 254, uno más que `pdu[253]`. Sonda `30 254`: `accepted=1 size=254`. Es el mismo defecto que C2, reintroducido en el transporte nuevo. **Corrección:** rechazar si `bytes - 2 > kMaxPdu`; la trama ASCII máxima legal es 513 caracteres = 255 bytes decodificados (SL §2.5.2.1).

**R2 — Los ejemplos ASCII no entran en el Arduino Uno, y el CI los da por buenos [V].**

| Ejemplo en Uno | RAM estática | Libre | Pila necesaria |
|---|---|---|---|
| `AsciiServer` | 1877 de 2048 | 171 | ≈ 310 |
| `AsciiClient` | **2091 de 2048** | negativa | — |

`AsciiClient` ocupa más RAM estática que la que tiene el micro; `AsciiServer` desborda la pila en la primera petición. `examples/README.md` los marca "AVR: yes", `build_examples.sh` los compila para `uno` y los cuenta como éxito (compilar no es entrar), y `avr_budget.sh` sólo mide RTU. Causa: `AsciiPort` reserva `rx_[512]` + `decoded_[256]` + un `Frame`. **Corrección:** decodificar los pares hexadecimales al vuelo directamente sobre el `Frame` (elimina ~770 bytes); agregar ASCII a `avr_budget.sh`; hacer que `build_examples.sh` falle si la RAM estática supera un umbral.

### Altos

**R3 — FC08/03 *Change ASCII Input Delimiter* está implementado al revés y deja sordo al servidor [V].** APP §6.8.1: el dato es `CHAR 00` y `CHAR` reemplaza al **LF de fin de mensaje**. La implementación toma el segundo byte y cambia el carácter de **inicio** (`:`). Sonda 37: ante la petición conforme `01 08 00 03 24 00`, el servidor responde `00 00` (debe ser eco), fija el delimitador en `0x00` y deja de responder a todo. El test `test_ascii_delimiter_change` usa el orden invertido (`00 CHAR`) y por eso pasa. **Corrección:** `CHAR = pdu[3]`, exigir `pdu[4] == 0`, eco exacto, y que cambie el terminador (el `:` inicial no cambia nunca).

**R4 — El modo escucha no es conforme (A9) [V].** APP §6.8.1: en modo escucha sólo se procesa FC08/01, y **sin enviar respuesta**. Sonda 31: en modo escucha el servidor responde a FC08/00 y responde a FC08/01. `Server::task` deja pasar cualquier FC08.

**R5 — FC0B y FC0C devuelven datos sin significado [V].**
- APP §6.9: el contador de eventos se incrementa por cada mensaje completado **con éxito** y **no** por respuestas de excepción. La implementación hace lo contrario. Sonda 33: tras 3 lecturas correctas devuelve 0; tras una excepción, 1.
- APP §6.10: cada byte de evento es un evento de recepción o de envío con bits definidos, `04` al entrar en modo escucha y `00` al reiniciar; el byte 0 es el **más reciente**. La implementación guarda `0x01` por cada excepción y en orden inverso.
- El test `test_server_comm_event_counter_and_log` sólo comprueba el código de función y el tamaño de la respuesta.

**R6 — La mitad de los contadores de diagnóstico nunca se actualiza [V].** De los ocho de SL apéndice A: 0C (errores de comunicación), 10 (NAK), 11 (ocupado) y 12 (desborde) no se incrementan en ningún lugar del código. Sonda 32: tras una trama con CRC inválido, FC08/0C devuelve 0 mientras `PortStats.crcErrors` vale 1. Además 0B cuenta sólo los mensajes dirigidos a este esclavo (la norma: todos los detectados en el bus) y 0E sólo se incrementa si la unidad no es 0.

R4, R5 y R6 juntos son el patrón que el plan marcaba como señal de alarma (§8.4): **funciones que responden "éxito" sin hacer lo que la norma dice**, acompañadas de tests que no comprueban el contenido.

### Medios

| ID | Hallazgo | Evidencia |
|---|---|---|
| R7 | Si `onAuthorize` rechaza un **broadcast**, el servidor transmite una excepción al bus. A un broadcast no se responde nunca (SL §2.1) | [V] sonda 34 |
| R8 | Cliente serie: un broadcast se envía aunque haya una transacción pendiente (dos tramas simultáneas en el bus), y una petición normal se acepta dentro de los 100 ms de *turnaround* posteriores a un broadcast | [V] sonda 35 |
| R9 | Un hook no puede hacer que el servidor responda 05, 06 u 08: devuelve `Result`, y todo lo que no sea 01–03 sale como 04. RQ-2 exige poder emitir los nueve códigos | [V] sonda 38 |
| R10 | `transport/` no pasa la compilación estricta (`-Werror`: 3 errores en `AsciiPort.cpp`, 2 en `RtuPort.cpp`) y el CI sigue sin aplicarla a esa carpeta, aunque `STATUS.md` lista "strict compile" | [V] |
| R11 | `Client::submit` devuelve 0 sin fijar `lastError()` cuando no hay *slot* libre | [L] |

### TLS (todo por lectura; nada compilado ni ejecutado por el auditor)

- `TlsClientPort` es una copia casi literal de `TcpClientPort`; bastaría `TcpClientPort<WiFiClientSecure>` con una sobrecarga de `connect(host)`.
- No hay extracción del rol del certificado. `onAuthorize(ctx, peer, function, address)` no recibe rol y `peer` es un índice de conexión, así que hoy la autorización por rol de SEC §8.4 no es implementable con esta API.
- Servidor sólo en ESP8266; ninguno en ESP32.
- Nada en la librería fija versión mínima, cifrados ni exige certificado de cliente: queda a cargo del sketch.
- `docs/TLS.md` atribuye "rol no autorizado → excepción 01" a R-65; es R-31.
- A favor: `docs/TLS.md` y `STATUS.md` lo declaran experimental y advierten no llamarlo "MODBUS/TCP Security". Eso es correcto y debe mantenerse. El plan pedía el documento de diseño **antes** del código; se hicieron juntos.

## 5. Documentación y afirmaciones que no se sostienen

| Dónde | Qué dice | Qué se comprobó |
|---|---|---|
| `docs/STATUS.md` | "A1–A11: … fixed"; "Audit closure" | A9 no cerrado; A7 y A11 parciales. El cierre lo emite el auditor |
| `docs/STATUS.md` | "core release candidate … from ATmega328P" | ASCII no entra en ATmega328P (R2) |
| `CHANGELOG.md`, *Known gaps* | "TLS is not implemented yet; FC08 sub 03 … still unsupported" | Contradice la sección *Added* del mismo archivo |
| `CHANGELOG.md` | *Fuzz* de 20k tramas; servidor 1286 B / cliente 1450 B | El test hace 5000; lo medido es 1350 / 1564 (como dice `STATUS.md`) |
| `docs/AVR.md` | 1286 / 1450 B | Desactualizado respecto de `STATUS.md` y de la medición |
| `docs/ARCHITECTURE.md` | — | **Sin cambios de contenido**: sigue con `serial.begin(9600)`, `Client client(serial)`, `agg.readHolding`, `Types.h`, rama `modular/v5`, "never blocks" |
| `docs/es/` | "Spanish documentation" | 6 archivos que suman 5 kB frente a 28 kB en inglés. `TLS.md`: 553 B contra 4831 B. Son resúmenes, no traducciones. No existe `CHANGELOG.es.md` ni versión en español de `ARCHITECTURE`, `TEST_MATRIX` ni de `examples/README` |
| `examples/README.md` | "Every example has a `USER SETTINGS` block" | Ningún ejemplo lo tiene; los ejemplos previos no se tocaron |
| `library.properties` | Frase corregida ("TLS in development") | El párrafo sigue diciendo "Build RTU/TCP/TLS servers and clients" |
| Tests | "CONF §9", "A9" | Varios tests nuevos sólo verifican FC y tamaño (R5) |

Sí se hizo y está bien: `CHANGELOG.md` con IDs de auditoría, `README.es.md`, encabezado raíz `src/ModbusForAllMCUs.h`, borrado del sketch duplicado, `docs/modbus/README.md`, guardia de memoria AVR en CI, prueba de interoperabilidad.

No se hizo: estructura `docs/en` + `docs/es` con paridad verificada en CI, comentarios Doxygen en la API pública, compilación en CI del código de la documentación, registros de decisión, guía de migración.

## 6. Estado frente a los requisitos del propietario

| Req. | Estado | Falta principal |
|---|---|---|
| RQ-1 Transportes | RTU y TCP funcionales; ASCII con dos críticos; TLS experimental y sin verificar | R1, R2, R3; TLS completo |
| RQ-2 Todas las opciones | Cliente con todos los métodos (07, 08, 0B, 0C, 11, 18, 2B, 14/15 múltiple): **hecho**. Servidor: diagnóstico y eventos no conformes | R4–R6, A11, R9; hook MEI 2B/0D; códigos de usuario 65–72 y 100–110; formato serie configurable; t1.5; agregador para las cuatro áreas |
| RQ-3 Norma oficial | Mejoró mucho en lo básico | Lo de §4 |
| RQ-4 Para humanos | Sin cambios de fondo | La API sigue devolviendo `bool`; ejemplos sin tocar; `ARCHITECTURE.md` obsoleto |
| RQ-5 Inglés + español | Iniciado | Paridad real |
| RQ-6 Cambios documentados | `CHANGELOG.md` existe y cita IDs | Contradicciones internas; versión en español |
| RQ-7 Todas las MCU | RTU entra en Uno (medido). Matriz declarada: Uno, Nano, Blue Pill, ESP32, ESP8266 | ASCII en AVR; Mega, STM32 con Ethernet, RP2040, UNO R4; nada probado en hardware |
| RQ-8 Roles | El editor escribió su propio "audit closure" | El cierre de fase lo emite el auditor |

## 7. Qué debe hacer el editor ahora

Orden estricto. No agregar funciones nuevas hasta terminar los pasos 1 a 3.

1. **Críticos nuevos:** R1 y R2. Con test de límite para R1 (253 aceptado, 254 rechazado) y con ASCII dentro de `avr_budget.sh` para R2. Si ASCII no entra en el Uno después de optimizar, quitarlo de la columna AVR y decirlo en `platforms`/`AVR.md`.
2. **Conformidad de lo ya declarado:** R3, R4, R5, R6 (cierran A9), A11 completo, A7 con R8, R7, M1 (ignorar FC 0 y ≥ 0x80), M5, R9. Cada uno con un test que compruebe **contenido**, usando los ejemplos de la norma: APP pág. 25–28 trae los ejemplos de FC0B y FC0C con sus bytes de evento.
3. **Corregir la documentación que hoy afirma cosas falsas:** `STATUS.md` (quitar "audit closure" y "A1–A11 fixed"; listar lo abierto), *Known gaps* del `CHANGELOG`, cifras de `AVR.md`, párrafo de `library.properties`, `ARCHITECTURE.md` reescrito desde el código, frase de `USER SETTINGS`.
4. **CI:** `-Werror` en `transport/` (R10); umbral de RAM en `build_examples.sh`; actualizar la versión fijada de PlatformIO.
5. **Pedir cierre de fase al auditor** antes de seguir. Recién después: pendientes M y N, API (fase 2), TLS (fase 5) y documentación bilingüe con paridad (fase 6), según el plan.

Regla para los tests nuevos: un test que sólo verifica el código de función y el tamaño de la respuesta **no** cuenta como evidencia de conformidad.

## Anexo — Sondas nuevas (30–38)

Fuente: `audits/reauditoria-probes.cpp`. Compilar desde la raíz del repositorio:

```bash
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs audits/reauditoria-probes.cpp \
    src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes2
./probes2 <n>
```

Contiene también las sondas 0–21 de la auditoría anterior, adaptadas a la API nueva.

| Sonda | Hallazgo | Salida actual | Salida esperada |
|---|---|---|---|
| 30 253 | R1 (control) | `accepted=1 size=253` | Igual |
| 30 254 | R1 | `accepted=1 size=254` | `accepted=0` |
| 31 | R4 | Respuestas en modo escucha: FC03=0, FC08/00=**1**, FC08/01=**1**; FC03 tras reinicio=1 | 0, 0, 0, 1 |
| 32 | R6 | `FC08/0B → 00 01`, `FC08/0C → 00 00`, `FC08/0E → 00 03`, con `crcErrors=1` en el puerto | 0B cuenta todas las tramas válidas del bus (incluida la de la unidad 2); 0C = 1 |
| 33 | R5 | FC0B tras 3 lecturas correctas: contador 0; tras 1 excepción: 1. FC0C: `0C 07 00 00 00 01 00 07 01` | Contador 3 y luego 3; bytes de evento con el formato de APP §6.10, el más reciente primero |
| 34 | R7 | 1 trama enviada al bus | 0 |
| 35 | R8 | Broadcast con transacción pendiente: aceptado, 2 tramas en el bus. Petición dentro del *turnaround*: aceptada | Rechazado con `Busy` en ambos casos |
| 36 | A11 | Regular: conformidad `81`, 5 objetos, último id `04`. Extendido desde `80`: devuelve 7 objetos, del 00 al 06, y no el `80` | Conformidad según lo soportado; regular hasta `06`; extendido devuelve el objeto `80` |
| 37 | R3 | Respuesta `:010800030000F4`; después el servidor no responde a nada | Eco `:010800032400D0`; luego acepta tramas terminadas en `$` y sigue exigiendo `:` al inicio |
| 38 | M5, M1, R9 | Unidad 77 respondida; FC `83` y `00` respondidos (2); hook "ocupado" sale como `98 04` | Sin respuesta a la unidad 77; 0 respuestas; `98 06` |
