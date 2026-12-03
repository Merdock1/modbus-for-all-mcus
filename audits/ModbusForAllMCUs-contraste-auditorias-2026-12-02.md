# Modbus for All MCUs — Contraste de auditorías externas e instrucciones para el mantenedor

- **Fecha:** 2026-12-02
- **Versión auditada:** `5.0.0-beta.2` (copia de trabajo del repositorio local; las auditorías externas la identifican como commit `5ad1868`, dato que el auditor no pudo comprobar porque no lee `.git`)
- **Autor:** auditor (Claude). No modifica código fuente; solo escribe en `audits/`.
- **Destinatario:** agente editor/mantenedor del repositorio.
- **Sondas ejecutables:** `audits/auditoria5-probes.cpp` y `audits/auditoria5-realip/Arduino.h` (instrucciones de compilación en la cabecera del `.cpp`).
- **Informes anteriores del auditor:** `audits/ModbusForAllMCUs-auditoria-integral-2026-12-02.md` (beta.1) y anteriores.

Este documento reemplaza, como lista de trabajo, a los cinco informes externos recibidos. Usa los identificadores `MF-xx` del informe consolidado externo para no duplicar registros, y agrega `MF-31` y `MF-32`, que son hallazgos propios del auditor.

---

## 1. Resumen

Se evaluaron cinco documentos externos (una auditoría inicial, dos contrastes con sondas, una evaluación de la auditoría y un informe consolidado). Cada afirmación verificable se reprodujo por ejecución sobre el código actual con ASan/UBSan.

Resultado:

- **Las auditorías externas son correctas en casi todo.** Sus afirmaciones de defecto se reprodujeron, con estas excepciones: una no es un defecto (aliasing en `Client::task`, MF-22), una no se puede decidir sin hardware (retardo DE/RE de 50 µs, MF-14), una es falsa (README en `alpha.2`) y dos están exageradas (límite 122/124 de FC15 y "docs/es son resúmenes").
- **`docs/STATUS.md` dice "no critical/high open" y eso hoy no es cierto.** Hay cinco defectos que comprometen la integridad de la comunicación o la autorización (bloque A).
- **El auditor encontró un defecto nuevo y más grave que los externos (MF-31):** el puerto RTU sobrescribe una trama ya validada antes de que el servicio la lea. En la sonda, un esclavo escribió en su propio registro el dato destinado a otro esclavo, respondió sin que le preguntaran y perdió la petición real. Es una regresión de la optimización O1 de beta.2. Esa optimización la recomendó el auditor en el informe integral sin advertir que requería esta guarda.
- La base sigue sana: 79/79 tests host, compilación estricta, presupuesto AVR, interoperabilidad y 19/19 ejemplos pasan (§2).

Orden de trabajo: bloque A completo antes de cualquier otra cosa; después B, C y D. No mezclar optimizaciones ni funciones nuevas con el bloque A.

---

## 2. Qué se verificó y qué no

| Verificación | Resultado |
|---|---|
| `pio test -e native` (ASan/UBSan) | 64/64 |
| `pio test -e native-transport` | 15/15 |
| Compilación estricta `-Werror` (core, services, RTU, ASCII) | sin errores |
| `scripts/avr_budget.sh` | OK: RTU servidor 652 B, cliente 979 B; ASCII servidor 663 B, cliente 990 B; pila `Pdu::process` 90 B |
| `scripts/interop_test.sh` | OK |
| `scripts/build_examples.sh` | 19/19 (Uno y Nano 664/979 B; Blue Pill 1788–2536 B; ESP32 ≈50–53 kB; ESP8266 TlsServer 29672 B) |
| Sondas propias `auditoria5-probes.cpp` | 23 sondas ejecutables con ASan/UBSan, sin errores de memoria; resultados citados abajo |
| `IPAddress` en los cores reales | leído en los fuentes instalados de AVR, ESP32, ESP8266 y STM32: en los cuatro el primer octeto queda en el byte bajo |

No verificado: hardware real, tiempos eléctricos de RS-485, handshake TLS, Ethernet cableado, Arduino IDE/arduino-cli, ESP-IDF, RTOS. Las salidas de sondas que citan los informes externos no se reutilizaron; todo lo citado aquí es de ejecución propia.

---

## 3. Veredicto sobre cada afirmación externa

| Afirmación externa | ID | Veredicto del auditor | Sonda |
|---|---|---|---|
| IPv4 invertida en `formatPeerAddress` | MF-01 | **Confirmado.** Con el stub del repo da `192.168.1.50`; con la semántica real da `50.1.168.192`. Afecta a los cuatro cores. | 1 |
| Escritura TCP/TLS parcial deja el socket abierto | MF-02 | **Confirmado.** Con 3, 7 y 9 bytes aceptados: `send_ok=0`, socket abierto, bytes huérfanos en el stream. | 2 |
| Broadcast del Gateway salta los controles del Client | MF-03 | **Confirmado y ampliado.** Además reenvía como broadcast una lectura (FC03), que `Client::submit` rechazaría. | 3 |
| `Server::task()` atiende sin `begin()` | MF-04 | **Confirmado.** `port_begun=0 responses=1`. El caso de `begin()` rechazado (T4) sí está corregido. | 4 |
| FC08/0x0014 no mantiene el borrado | MF-05 | **Confirmado y ampliado.** También se restaura tras 0x000A (borrar contadores) y tras 0x0001. | 5 |
| Aggregator no escribe en mapa ReadOnly | MF-06 | **Confirmado**, con bloque `ReadOnly` y con `setReadOnly(true)`. Además falla en silencio. | 6 |
| FC15 escribe antes de validar todo | MF-07 | **Confirmado.** `writeFile_calls=1` al rechazar el segundo subpedido. | 7 |
| FC15 usa el límite 124 en vez de 122 | MF-07 | **Cierto pero sin efecto práctico.** 123 palabras no caben en el PDU y se rechazan por tamaño. Corregir por coherencia. | 7 |
| FC08: longitud, Restart, delimitador | MF-08 | **Confirmado** en los tres puntos. | 8 |
| Autorización no ve la escritura de FC17 | MF-09 | **Confirmado, y es explotable.** Con una política "solo direcciones < 10", un FC17 con lectura en 0 y escritura en 20 escribió `0xBEEF` en el registro 20. | 9 |
| Starvation de clientes TCP | MF-10 | **Confirmado.** 200 ciclos: cliente A atendido 200 veces, cliente B 0. | 10 |
| `find(0)` elige un cliente cualquiera | MF-11 | **Confirmado.** 11 bytes escritos a un cliente no relacionado. Hoy lo alcanza solo código interno. | 11 |
| `RegisterBank` da la vuelta en 0xFFFF; `count()` trunca | MF-12 | **Confirmado.** `count()` con 80000 registros devuelve 14464. Solo API directa; el camino PDU valida rango. | 12 |
| RTU no actualiza `lastByteUs_` al transmitir; overrun contado como framing | MF-13 | **Confirmado** ambos. | 13 |
| Retardo DE/RE de 50 µs corta el bit de parada | MF-14 | **No demostrado.** Depende de `flush()` de cada core. Queda como verificación de hardware. | — |
| ASCII acepta CR dentro de la trama | MF-15 | **Confirmado**, incluso entre los dos nibbles de un byte. | 15 |
| `lastError()` obsoleto tras argumento inválido | MF-16 | **Confirmado.** | 16 |
| Callback de broadcast se ejecuta dentro de la llamada | MF-17 | **Confirmado.** No hay garantía documentada en contra; es contrato sin definir. | 17 |
| Punteros de resultado retenidos hasta el callback | MF-18 | **Confirmado por lectura** y sin documentar en `docs/API.md` ni `docs/es/API.md`. | — |
| Paginación FC2B no cuenta en estadísticas | MF-19 | **Confirmado:** 2 tramas enviadas, `stats.requests=1`. Es semántica a definir, no corrupción. | 25 |
| `TlsClientPort::peerInfo` informa puerto 802 fijo | MF-20 | **Confirmado.** Conectado a 1502, informa 802. | 20 |
| `idleTimeoutMs_` muerto en `TcpClientPort` | MF-21 | **Confirmado.** Sin inicializar y sin uso. | — |
| Aliasing `Frame& response = request_` corrompe callbacks (ALTO-4) | MF-22 | **No es un defecto.** Con 3 pendientes y reentrada en el primer callback, por timeout y por desconexión: unidades 1,2,3 y transacciones 1,2,3 correctas. | 22 |
| `examples/README.md` dice excepción 02 para ruta ausente | MF-23 | **Confirmado.** El código responde `0A`. | 23 |
| Aggregator sin indicador de frescura | MF-24 | **Confirmado.** 49 timeouts y el mapa sigue mostrando el valor viejo. | 24 |
| README muestra `alpha.2` | — | **Falso.** `README.md`, `README.es.md` y `library.properties` dicen `5.0.0-beta.2`. | — |
| `docs/es/` son resúmenes | MF-28 | **Parcial.** API, ARCHITECTURE, PROTOCOL y PLATFORMS están a la par. Resumidos: TEST_MATRIX (701 B contra 2893), STATUS (2656 contra 4067), AVR (998 contra 1844), TLS (3529 contra 5408). |  — |

Correcciones a informes anteriores del propio auditor: el informe integral decía que la documentación en español era ≈7 kB contra 28 kB; eso era beta.1 y ya no aplica. Los hallazgos T1 y T2 se implementaron en beta.2, pero la implementación trajo MF-01, MF-06 y MF-09. T4 quedó corregido a medias (MF-04).

---

## 4. Bloque A — bloqueantes (integridad de comunicación, datos y autorización)

### MF-31 (nuevo) — `RtuPort` sobrescribe una trama validada antes de que el servicio la lea

- **Archivos:** `src/modbus/transport/RtuPort.cpp` (`task`, `parse`), y por contrato `Port.h`.
- **Causa:** desde O1 el puerto recibe directamente en `pending_`, el mismo `Frame` que entrega con `receive()`. Dentro de `task()`, cuando el bucle detecta el silencio t3.5 llama a `parse()`, que marca `hasPending_`, y **sigue leyendo** los bytes de la trama siguiente sobre ese mismo `Frame`. El servicio recibe después una mezcla: unidad y primeros bytes de la trama nueva, resto y tamaño de la anterior, sin CRC que lo proteja.
- **Condición:** bus con más tráfico que el propio (multipunto) y un `loop()` que tarda más que t3.5 entre dos llamadas a `task()` (≈4 ms a 9600 bps, 1,75 ms por encima de 19200 bps).
- **Evidencia (sonda 27):** llega el eco del esclavo 2 "escribir registro 7 = 99"; 6 ms después llegan los primeros 4 bytes de una petición para la unidad 1. Resultado: `holding[7]=99` en la unidad 1 (debía ser 0), una respuesta de 8 bytes enviada mientras el maestro todavía transmite, y la petición real perdida (`requests=1`, `holding[1]=0`), porque el servidor responde sobre el mismo buffer y rompe el CRC de lo que sigue llegando.
- **Cambio requerido:**
  1. `RtuPort::task()` no debe tocar `pending_` mientras `hasPending_` sea verdadero: retornar al inicio si `hasPending_`, y retornar inmediatamente después de un `parse()` dentro del bucle que haya dejado `hasPending_` en verdadero. Los bytes siguientes quedan en el buffer de la UART para la próxima llamada.
  2. Revisar con el mismo criterio `AsciiPort::task()` (hoy retorna tras `finishFrame`, pero un `:` con `hasFrame_` verdadero reinicia el frame entregado) y documentar en `Port.h` la regla: el `Frame*` de `receive()` es válido y estable hasta la siguiente llamada a `task()`, y `task()` no lo modifica mientras esté pendiente.
- **No debe cambiar:** el consumo de RAM de O1 (no volver a un segundo `Frame`).
- **Regresión:** convertir la sonda 27 en test de `test_rtu`: tras la secuencia, `holding[7]==0`, cero respuestas espurias, y la petición real se ejecuta (`holding[1]==5`, una respuesta). Añadir el caso de dos tramas válidas completas sin consumir la primera: la primera se entrega intacta.
- **Documentación:** `CHANGELOG`, `docs/ARCHITECTURE.md` (contrato de `receive()`), y nota en `docs/PROTOCOL.md` sobre la limitación conocida: dos tramas que ya están completas en el buffer de la UART se leen sin separación temporal y se descartan por CRC.

### MF-02 — Escritura TCP/TLS parcial deja la sesión desincronizada

- **Archivos:** `TcpPort.h` (`TcpServerPort::send`, `TcpClientPort::send`), `TlsPort.h` (`TlsClientPort::send`).
- **Evidencia (sonda 2):** con 3, 7 o 9 bytes aceptados por el socket, `send()` devuelve `false` y el socket sigue abierto con esos bytes ya enviados.
- **Cambio requerido:** si cualquiera de las dos escrituras devuelve menos de lo pedido, cerrar esa conexión (`drop(slot)` en el servidor, `client_.stop()` en los clientes) y contar el error en `PortStats`. No reintentar sobre el mismo stream. No usar un buffer contiguo de 260 B en pila en AVR; mantener las dos escrituras es aceptable si se cierra ante fallo.
- **Regresión:** socket falso con presupuesto de escritura de 0, 3, 7, 9 bytes: `send()` falso, conexión cerrada, y un segundo `send()` no escribe nada. Caso equivalente para `TcpClientPort` y `TlsClientPort` (el `Client` debe terminar la transacción con `ConnectionLost`).

### MF-03 — El broadcast del Gateway no pasa por los controles del Client

- **Archivos:** `Gateway.cpp` (`task`), `Client.h` (`sendOnly`).
- **Evidencia (sonda 3):** con una petición unicast pendiente en el bus serie, el broadcast se transmite igual (2 tramas); dos broadcasts más salen en la misma vuelta sin los 100 ms de turnaround (4 tramas); un FC03 marcado como broadcast se reenvía.
- **Cambio requerido:** eliminar el uso de `sendOnly()` en el Gateway. El broadcast debe ir por `Client::requestRaw(up, nullptr, nullptr)`, que ya aplica función permitida, pendiente y turnaround. Si devuelve `Busy`, encolarlo en la cola FIFO existente y reintentarlo desde `pump()` (un broadcast no necesita `Context` porque no hay respuesta que devolver). Si la cola está llena se descarta sin responder. Retirar `sendOnly()` de la API pública o marcarlo como no apto para líneas serie.
- **Regresión:** broadcast con unicast pendiente (no sale hasta que termina), dos broadcasts seguidos (el segundo espera el turnaround), broadcast de función de lectura (no se reenvía), y que nunca se envíe respuesta al maestro.

### MF-01 — Dirección IPv4 invertida en placas reales

- **Archivos:** `TcpPort.h` (`formatPeerAddress`), `test/stubs/Arduino.h`.
- **Evidencia (sonda 1):** `192.168.1.50` con el stub del repo; `50.1.168.192` con la semántica real (`probes5ip`).
- **Cambio requerido:** formatear con `ip[0]`…`ip[3]`. Cambiar el stub para que `IPAddress` guarde bytes en orden y tenga `operator[]`, igual que los cores (referencia en `audits/auditoria5-realip/Arduino.h`).
- **Regresión:** test con `IPAddress(192,168,1,50)` → `"192.168.1.50"`, que falle con el código actual una vez corregido el stub. Test de lista blanca con una IP permitida y otra no.

### MF-09 — La autorización no ve qué se escribe ni cuánto

- **Archivos:** `Server.h`, `Server.cpp` (`task`).
- **Evidencia (sonda 9):** política "solo direcciones < 10"; FC17 con lectura en 0 y escritura en 20: el hook recibió dirección 0 y el registro 20 quedó en `0xBEEF`.
- **Alcance real, más amplio que FC17:** el hook recibe solo la dirección inicial, no la cantidad. Un FC10 que empieza en 9 con 5 registros pasa la misma política y escribe 9–13. En FC08, FC14, FC15 y FC2B los bytes `pdu[1..2]` no son una dirección.
- **Cambio requerido:** nuevo hook con una vista completa del pedido, por ejemplo `struct AuthRequest { function; isWrite; readAddress; readCount; writeAddress; writeCount; hasAddress; }` y `onAuthorizeRequest(cb(ctx, const PeerInfo&, const AuthRequest&))`. Mantener `onAuthorize`/`onAuthorizePeer` por compatibilidad con estas reglas documentadas: para FC17 se invocan dos veces, una como lectura (dirección de lectura) y otra como escritura (dirección de escritura), y ambas deben autorizar; para funciones sin dirección reciben 0.
- **Regresión:** FC17 con escritura fuera de lo permitido → excepción 01 y el banco intacto; FC17 permitido → ejecuta; FC10 que cruza el límite permitido → rechazado con el hook nuevo.
- **Documentación:** `docs/API.md` y `docs/es/API.md`, con un ejemplo de política por rango.

---

## 5. Bloque B — corrección necesaria antes de declarar el núcleo robusto

### MF-04 — `Server` atiende antes de `begin()`
- **Archivo:** `Server.h` (`blocked_ = false`).
- **Cambio:** inicializar bloqueado; solo un `begin()` exitoso desbloquea.
- **Regresión:** `task()` sin `begin()` no responde; tras `begin()` correcto responde; tras `begin()` fallido sigue bloqueado. Revisar que tests, ejemplos y `Aggregator`/`Gateway` llamen `begin()`.

### MF-05 — Contador de overrun (FC08 0x12) se restaura
- **Archivo:** `Server.cpp` (`task`, asignación absoluta de `counters[7]`).
- **Cambio:** acumular por diferencia con un `lastOverrunErrors_`, igual que `lastRxFrames_`. Contemplar `resetStats()` del puerto (valor menor que el último visto).
- **Regresión:** 5 overruns → FC08/0x14 → varias `task()` → 0; dos overruns nuevos → 2. Mismo caso tras 0x000A y 0x0001.

### MF-06 — Un mapa de solo lectura no puede ser actualizado por la propia aplicación
- **Archivos:** `RegisterBank.h/.cpp`, `Aggregator.cpp` (`onRead`).
- **Alcance:** no es solo el Aggregator. Con `StaticBank` el sketch tampoco tiene forma de actualizar un bloque `ReadOnly`, porque el almacenamiento es privado y `write()` lo rechaza.
- **Cambio:** separar política remota de actualización local. Recomendado: nuevo método de aplicación (`update(Address, value)` y `update(Address, values, count)`) que valida mapeo y rango pero ignora `ReadOnly`, `setReadOnly()` y el validador. `Aggregator::onRead` lo usa y **comprueba el valor de retorno**. Alternativa válida: quitar las comprobaciones de solo lectura de `write()`, ya que `Pdu` siempre llama antes a `checkWrite()`; requiere revisar que ningún camino de `Pdu` escriba sin `checkWrite()`.
- **Regresión:** mapa `ReadOnly`: el sondeo del Aggregator actualiza el valor y un FC06 remoto al mismo registro sigue recibiendo excepción 03.

### MF-07 — FC15 ejecuta escrituras antes de validar el pedido completo
- **Archivo:** `Pdu.cpp`, caso `0x15`.
- **Cambio:** primera pasada sin efectos (tipo de referencia, longitudes, archivo, registro, tamaño total); segunda pasada con `writeFile()`. Usar `kMaxFileRecordWriteWords`.
- **Contrato a documentar:** si el backend falla en un subpedido posterior, los anteriores ya se escribieron (sonda 7: `writes_done=1`). La especificación no exige transacción; decirlo en `docs/API.md` (`DeviceHooks::writeFile`).
- **Regresión:** subpedido 1 válido + 2 inválido → cero llamadas a `writeFile()`.

### MF-08 — FC08: validación por subfunción
- **Archivo:** `Pdu.cpp`, caso `0x08`.
- **Cambio:**
  - Subfunción 0x0000: eco de longitud variable, como hoy.
  - Resto: exigir `frame.size == 5`; si no, excepción 03.
  - 0x0001: dato `0x0000` conserva el registro de eventos, `0xFF00` lo borra, otro valor → excepción 03. Hoy siempre lo borra (sonda 8: longitud 2 → 1).
  - 0x0003: rechazar con excepción 03 los delimitadores `:`, CR, dígitos hexadecimales (`0-9`, `A-F`, y `a-f` si el parser los acepta) y valores ≥ 0x80. Hoy se aplican los cuatro probados.
- **Regresión:** tabla de casos por subfunción con respuesta exacta. Fuente: APP V1.1b3 §6.8, en `docs/modbus/`.

### MF-10 — Un cliente TCP puede dejar sin servicio a los demás
- **Archivo:** `TcpPort.h` (`TcpServerPort::task`).
- **Cambio:** cursor rotatorio: empezar cada vuelta en el slot siguiente al último atendido.
- **Regresión:** sonda 10: con A siempre ocupado, B debe ser atendido dentro de `kMaxTcpClients` ciclos.

### MF-11 — `peer == 0` selecciona un cliente arbitrario
- **Archivo:** `TcpPort.h` (`find`).
- **Cambio:** devolver `nullptr` con `peer == 0`.
- **Regresión:** `send()` con `peer=0` devuelve falso y no escribe en ningún socket.

### MF-18 — Vida útil de los buffers del cliente
- **Archivos:** `docs/API.md`, `docs/es/API.md`, comentarios de `Client.h`, ejemplos de cliente.
- **Cambio:** documentar que `values`, `buffer`, `length`, `count` y `records` deben seguir existiendo hasta el callback o el timeout; un buffer local de una función que retorna antes es memoria inválida. Los ejemplos deben usar almacenamiento global o estático e imprimir el error recibido.

---

## 6. Bloque C — robustez, contrato de API y documentación

| ID | Archivo / función | Cambio | Prueba |
|---|---|---|---|
| MF-12 | `RegisterBank::read/write` multiregistro, `count()` | Rechazar si `offset + count > 0x10000`; `count()` devuelve `uint32_t` | `write(holding(0xFFFF), v, 2)` falso; 80000 registros → 80000 |
| MF-13 | `RtuPort::send`, `parse` | Actualizar `lastByteUs_` tras `flush()`; trama completa con otra pendiente cuenta en `overrunErrors` | Dos `send()` seguidos separados por t3.5; contador correcto |
| MF-15 | `AsciiPort::task` | CR solo válido inmediatamente antes del delimitador final; en otro lugar, error de trama | Las dos tramas de la sonda 15 se rechazan; la normal se acepta |
| MF-16 | `Client.cpp`, todos los retornos tempranos | Fijar `lastError_ = InvalidArgument` (un helper común) | Cada método con argumento inválido: falso, `InvalidArgument`, nada enviado |
| MF-17 | `Client::submit` (broadcast) | Definir y documentar: el callback de un broadcast se ejecuta dentro de la llamada. Si se prefiere diferirlo a `task()`, es cambio de API a anotar en CHANGELOG | Test del orden llamada/callback |
| MF-19 | `Client::restartDevicePage` | Documentar que `stats.requests/responses` cuentan operaciones lógicas y que el buffer no es válido si la operación termina con error | Sonda 25 como test |
| MF-20 | `TlsClientPort::connect/peerInfo` | Guardar y devolver el puerto real | Conectar a 1502 → 1502 |
| MF-21 | `TcpClientPort::idleTimeoutMs_` | Eliminar el campo | Compilación estricta |
| MF-23 | `examples/README.md` y traducción | Ruta ausente: `0A` en TCP, silencio en serie | Sonda 23 |
| MF-28 | `docs/es/TEST_MATRIX.md`, `STATUS.md`, `AVR.md`, `TLS.md` | Llevar a paridad con el inglés | Revisión |
| — | `docs/STATUS.md` y `docs/es/STATUS.md` | Quitar "no critical/high open" hasta cerrar el bloque A; listar MF-xx abiertos | Revisión |

---

## 7. Bloque D — hoja de ruta (no son defectos del contrato actual)

- **MF-14 — DE/RE:** medir con analizador lógico en cada placa y core que el bit de parada termina antes de bajar DE. Exponer `setDePostDelayUs()` si varía. No cambiar el valor por defecto sin medición.
- **MF-24 — Calidad del dato en Aggregator:** estado por esclavo (último resultado, antigüedad, contador de fallos) y soporte de las cuatro áreas. Prioritario para uso industrial.
- **MF-25 — Filtro de funciones en Gateway:** bloquear por defecto FC08/0x0001 y 0x0004 desde TCP hacia serie.
- **MF-26 — Reconexión TCP:** ejemplo y documentación; la biblioteca no reconecta sola.
- **MF-27 — ESP-IDF y RTOS:** hooks de bloqueo y reloj inyectable en los puertos (T3 del informe integral).
- **MF-32 (nuevo) — Desalojo de conexiones TCP:** con los slots llenos, una conexión nueva cierra la más antigua sin actividad (sonda 26). Es lo que indica la guía Modbus TCP, pero permite que cualquier host desaloje clientes legítimos. Agregar un tiempo mínimo de inactividad antes de desalojar y la posibilidad de marcar conexiones prioritarias, como describe la misma guía.
- **MF-29, MF-30 — Rendimiento:** búsqueda de bloques y CRC por tabla; solo con medición previa en AVR.
- Siguen abiertos del informe integral: pruebas en hardware, TLS según la especificación de seguridad (rol X.509, servidor ESP32, handshake real), nivel "fácil" de la API, ejemplo Ethernet W5x00 en CI, versión de PlatformIO fijada en CI.

---

## 8. Reglas para el mantenedor

1. Un cambio por hallazgo, con su ID en el mensaje de commit.
2. Cada corrección trae un test que falla con el código actual y pasa con el corregido. No modificar un test existente para que pase sin justificar por qué el comportamiento anterior era incorrecto.
3. Para tramas de protocolo, usar los PDF de `docs/modbus/` como fuente.
4. Actualizar `CHANGELOG.md`, `CHANGELOG.es.md`, `docs/STATUS.md` y su traducción **después** de integrar y probar, no antes.
5. Un hallazgo se cierra cuando su prueba de regresión está en el repo y pasa junto con: `pio test -e native`, `pio test -e native-transport`, compilación estricta, `avr_budget.sh`, `interop_test.sh` y `build_examples.sh`.
6. No subir la etiqueta de versión ni declarar "sin críticos/altos" hasta cerrar el bloque A y que el auditor lo confirme por ejecución.
7. Cambios de API pública (MF-06, MF-09, MF-12 `count()`, MF-17) requieren confirmación del propietario antes de implementarse.

## 9. Decisiones que corresponden al propietario

1. **MF-09:** aceptar el hook nuevo `onAuthorizeRequest` y la doble invocación de los hooks antiguos para FC17.
2. **MF-06:** método nuevo `update()` (recomendado) o cambiar la semántica de `write()`.
3. **MF-17:** callback de broadcast inmediato y documentado (recomendado, sin costo de RAM) o diferido a `task()`.
4. Siguen pendientes del informe integral: confirmar D-2 y D-7, nivel "fácil" de la API, alcance de ESP-IDF y placas disponibles para pruebas en hardware.

## 10. Cómo reproducir

```
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
    audits/auditoria5-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes5
./probes5            # todas
./probes5 27         # una sola

# sonda 1 con la semantica real de IPAddress
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Iaudits/auditoria5-realip -Itest/stubs \
    -DMODBUS_HOST=1 audits/auditoria5-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes5ip
./probes5ip 1
```

Números de sonda: 1 MF-01 · 2 MF-02 · 3 MF-03 · 4 MF-04 · 5 MF-05 · 6 MF-06 · 7 MF-07 · 8 MF-08 · 9 MF-09 · 10 MF-10 · 11 MF-11 · 12 MF-12 · 13 MF-13 · 15 MF-15 · 16 MF-16 · 17 MF-17 · 20 MF-20 · 22 MF-22 · 23 MF-23 · 24 MF-24 · 25 MF-19 · 26 MF-32 · 27 MF-31.
