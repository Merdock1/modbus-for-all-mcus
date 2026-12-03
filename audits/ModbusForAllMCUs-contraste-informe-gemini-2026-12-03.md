# Modbus for All MCUs — Evaluación del informe externo "Gemini" e instrucciones para el editor

- **Fecha:** 2026-12-03
- **Informe evaluado:** `informe_de_auditor_a_y_mejoras_librer_a_modbus geminis.md` (externo; análisis estático, sin ejecución).
- **Código contra el que se contrastó:** árbol de trabajo actual, posterior a `5.0.0-beta.2`, que ya incluye `PollTable`, `ModbusEasy.h`, `modbus::Coil`, los ajustes S-2 a S-6 y los textos de error en flash. El auditor no lee `.git`.
- **Autor:** auditor (Claude). No modifica código fuente.
- **Sondas:** `audits/auditoria7-probes.cpp` (instrucciones en su cabecera).

## 1. Veredicto

**El informe es correcto: todas sus afirmaciones verificables se reprodujeron por ejecución o se confirmaron en el código.** Es el informe externo más certero de los recibidos y encontró dos defectos reales en código que el auditor todavía no había revisado (la capa fácil, recién implementada) y uno en código que el auditor ya había revisado sin verlo (el bucle de identificación de dispositivo).

Ajustes del auditor a su lectura:

- **Severidades.** Las dos más altas están algo infladas. El desbordamiento de `PollTable` es corrupción de memoria real, pero lo dispara el propio sketch con un argumento fuera de rango, no un atacante desde la red: es un defecto alto, no una vulnerabilidad crítica. El bucle de `accept()` no es "indefinido" en una placa real, donde lo limita la cantidad de conexiones en espera.
- **Tres puntos ya estaban registrados** por el auditor en informes anteriores: desalojo de conexiones TCP (MF-32), envío serie bloqueante (M3) y los 250 B por esclavo del `Aggregator`.
- **No cubre** el cumplimiento de la instrucción de la capa fácil; el auditor agrega dos observaciones propias en §5.

Estado general del repositorio al momento de la evaluación: 104 + 25 = **129 tests** pasan, `avr_budget.sh` OK, **26/26** ejemplos compilan. Nada se probó en hardware.

## 2. Contraste afirmación por afirmación

| # | Afirmación del informe | Veredicto | Evidencia (sonda) |
|---|---|---|---|
| 2.1 | Desbordamiento de pila en `PollTable::startBroadcast()` | **Confirmado** | (1) `writeHolding(id=0, count=200)` se acepta; al ejecutar, ASan informa `stack-buffer-overflow`, escritura en `PollTable.cpp` dentro de `startBroadcast`. El pedido necesita 406 bytes y el `Frame` tiene 253 |
| 2.1 | `add()` no valida `count` contra los límites | **Confirmado**, también sin broadcast | (11) Con `id=5, count=200` la línea se acepta, nunca envía nada y queda fallando con `invalid argument` para siempre |
| 2.2 | Bucle sin fin en `ReadDeviceIdAll` | **Confirmado** | (2) Un esclavo que responde siempre "sigue, próximo objeto 0, cero objetos": 2001 peticiones en 1000 s simulados, ningún callback, ningún timeout, y el cliente rechaza cualquier otra petición con `transport busy` |
| 2.3 | `accept()` con bucle sin cota | **Confirmado en simulación; menor en la práctica** | (3) Con 100000 conexiones en espera, una sola llamada a `task()` las acepta todas. En una placa real la pila TCP limita cuántas hay en espera por llamada |
| 2.3 | Desalojo de clientes legítimos; `idleTimeoutMs` por defecto 0 | **Confirmado; ya registrado** | Es MF-32. El comportamiento sigue la guía Modbus TCP, pero conviene hacerlo configurable |
| 3.1 | `setUnit()` salta la validación de `begin()` | **Confirmado** | (4) Servidor serie en unidad 1: tras `setUnit(0)` responde a las unidades 9 y 33 y ejecuta la escritura. Con `setUnit(250)` responde en una dirección reservada |
| 3.2 | Los hooks antiguos de autorización no ven la cantidad | **Confirmado; ya conocido** | Lo señaló el auditor al verificar MF-09. `docs/API.md` describe el hook nuevo pero no advierte que los antiguos no sirven para políticas por rango |
| 3.3 | Vuelta de dirección en `Aggregator::addHolding()` | **Confirmado** | (5) `addHolding(to=0xFFFF, count=2)` devuelve `true`; tras un sondeo correcto no se guarda nada y no se informa error |
| 3.4 | `serverId()` antiguo descarta la capacidad | **Confirmado** | (6) Un hook antiguo que escribe 300 bytes: ASan informa desbordamiento del `Frame` (268 bytes). Requiere un error en el hook del usuario, pero la librería no lo puede impedir con esa firma |
| 4.1 | ~500 B de pila en FC14/FC15 | **Cierto; ya medido** | Desactivado por defecto en ATmega328P. En el resto sigue siendo el pico de pila de la librería |
| 4.2 | 250 B por esclavo en `Aggregator` | **Cierto; ya registrado** | (7) `sizeof(Aggregator)` = 1232 B con 4 esclavos |
| 4.3 | `send()` bloquea y los comentarios dicen "nunca bloquea" | **Cierto** | El bloqueo es M3 (≈9 ms una respuesta corta, hasta ≈293 ms la trama máxima a 9600 bps). Lo nuevo y válido es la contradicción: `Server.h:54`, `PollTable.h`, `ModbusEasy.h` y `README.md` dicen "never blocks" |
| 4.4 | Reloj global en `PollTable` | **Confirmado** | (9) Usada sin `setClock()`: una línea de 100 ms hace 1 petición en 4 s y se detiene. Además el reloj es compartido por todas las tablas |
| 4.5 | `Gateway::contexts_` dimensionado con `MODBUS_MAX_ROUTES` | **Confirmado** | (8) Pasarela TCP→TCP con 8 peticiones simultáneas: se reenvían 4 y el resto espera en cola, aunque el cliente admite 8 |

## 3. Correcciones pedidas — bloque A (antes de cualquier otra cosa)

### G7-1 — `PollTable`: validar la cantidad y proteger la construcción del broadcast

- **Archivo:** `src/modbus/services/PollTable.cpp` (`add`, `startBroadcast`).
- **Cambio:**
  1. En `add()`, rechazar (devolver -1) si `count` supera el límite de su operación: `kMaxReadWords` (125) para lecturas de registros, `kMaxReadBits` (2000) para lecturas de bits, `kMaxWriteWords` (123) para escritura de registros, `kMaxWriteBits` (1968) para escritura de coils. Rechazar también si `address + count` supera 0x10000.
  2. En `startBroadcast()`, una guarda propia antes de escribir en el `Frame` (no depender solo de `add()`).
  3. Preferible: que el broadcast no construya la trama a mano. `Client::writeHolding`/`writeCoils` ya validan y construyen; el motivo de hacerlo aparte era que el aviso de fin llega dentro de la llamada, y eso se resuelve marcando el estado antes de llamar.
- **Regresión:** cada una de las seis funciones con `count` en el límite (aceptada) y en el límite + 1 (rechazada con -1); broadcast con el máximo permitido ejecutado bajo ASan sin informe; sonda 1 sin desbordamiento.

### G7-2 — `Client`: terminar siempre la lectura de identificación por páginas

- **Archivo:** `src/modbus/services/Client.cpp` (`task`, rama `ReadDeviceIdAll`; `restartDevicePage`).
- **Cambio:** tratar como `BadFrame` y terminar la operación cuando una respuesta dice "sigue" y (a) no trae objetos, o (b) el identificador del próximo objeto no es mayor que el último pedido. Con eso el número de páginas queda acotado por el rango de identificadores (0 a 255). Además, que el timeout cubra la operación completa en vez de reiniciarse en cada página, o documentar por qué se reinicia.
- **Regresión:** sonda 2: la operación termina con `BadFrame` tras la primera página inválida, el callback se ejecuta una vez y el cliente vuelve a aceptar peticiones. Caso normal de dos páginas sigue funcionando (ya hay test).
- **Alcance:** la función está desactivada por defecto en ATmega328P; afecta al resto.

### G7-3 — `Server::setUnit()`: misma validación que `begin()`

- **Archivo:** `src/modbus/services/Server.h`, `Server.cpp`.
- **Cambio:** en línea serie, `setUnit()` con 0 o mayor que 247 no se aplica y devuelve `false` (la función pasa a devolver `bool`). El comentario actual dice "begin() must succeed again", pero el código no lo exige; alinear comentario y código.
- **Regresión:** sonda 4: tras `setUnit(0)` y `setUnit(250)` el servidor sigue respondiendo solo en su unidad anterior. En TCP, `setUnit(0)` sigue permitido.

## 4. Correcciones pedidas — bloque B

| ID | Archivo | Cambio | Prueba |
|---|---|---|---|
| G7-4 | `Aggregator.cpp` (`addHolding`) | Rechazar si `to + count > 0x10000` y si `from + count > 0x10000` | Sonda 5 devuelve `false` |
| G7-5 | `TcpPort.h` (`accept`) | Aceptar como mucho `kMaxTcpClients` conexiones por llamada a `task()` | Sonda 3: no más de 4 por llamada |
| G7-6 | `PollTable.h/.cpp`, `ModbusEasy.h` | El reloj pasa a ser miembro, recibido en el constructor (`PollTable(Client&, Clock)`), con `millis` por defecto en Arduino. Quitar el reloj global y `setClock()` estático | Sonda 9: dos tablas con relojes distintos funcionan; no hay forma de crear una tabla sin reloj en Arduino |
| G7-7 | `Server.h:54`, `PollTable.h`, `ModbusEasy.h`, `README.md` y traducción | Reemplazar "never blocks" por la verdad: no espera respuestas ni usa `delay()`, pero en línea serie retorna cuando la trama terminó de salir. Remitir a la tabla de tiempos de `docs/` | Revisión |
| G7-8 | `docs/API.md` y traducción, comentario en `Server.h` | Advertencia de seguridad: `onAuthorize` y `onAuthorizePeer` reciben solo la dirección inicial; para políticas por rango hay que usar `onAuthorizeRequest`. Marcarlos como obsoletos en la documentación | Revisión |
| G7-9 | `DeviceHooks.h`, documentación | Marcar `serverId(data, length)` como obsoleta y advertir que no conoce la capacidad (249 bytes como máximo). Mantenerla por compatibilidad | Sonda 6 queda como caso documentado |
| G7-10 | `Gateway.h` | Dimensionar `contexts_` con una macro propia (`MODBUS_GATEWAY_PENDING`, por defecto igual a `MODBUS_MAX_PENDING`) | Sonda 8: 8 de 8 reenviadas. Publicar el cambio de RAM del Gateway |

Decisión del propietario necesaria antes de hacerlo (no implementar sin aprobación):

- **Política de desalojo TCP (MF-32, 2.3 del informe):** hacer configurable entre "cerrar la más antigua" (actual) y "rechazar la nueva", con un tiempo mínimo de inactividad antes de desalojar.
- **Atributo `[[deprecated]]` en el código** para G7-8 y G7-9: produce avisos de compilación en sketches existentes. La alternativa sin efecto sobre nadie es marcarlo solo en la documentación, que es lo pedido arriba.

Siguen en hoja de ruta, sin cambios: pila de FC14/FC15 (4.1), búfer por esclavo del `Aggregator` (4.2) y transmisión serie sin bloqueo (4.3).

## 5. Observaciones propias sobre la capa fácil

Al contrastar el informe se revisó `ModbusEasy.h` y `PollTable` contra la instrucción del 3 de diciembre:

- **E7-1 — Falta la variante de `begin()` con pines para ESP32** en `ModbusRtuSlave` y `ModbusRtuMaster` (§3.2 y §3.3 de la instrucción). Hoy en ESP32 `begin(baud)` abre el puerto en los pines por defecto; quien necesite otros tiene que usar el constructor para `Stream`.
- **E7-2 — Cada línea de la tabla ocupa 22 B en AVR** (medido: `sizeof(PollTable)` = 94 B con 4 líneas), por encima de los 20 B que la instrucción fijaba como límite para avisar al propietario. Causa: `everyMs` se guarda en 32 bits aunque el parámetro es de 16, y cuatro indicadores ocupan un byte cada uno. Con `everyMs` de 16 bits y los indicadores en un solo byte quedarían 17 B.
- Medición actual en Arduino Uno: `EasyRtuSlave` 700 B (el servidor equivalente, 680 B: dentro del margen de 24 B) y `EasyRtuMaster` 1099 B.

## 6. Reglas y orden

Las mismas de las rondas anteriores: un commit por identificador; cada corrección con un test que falla antes y pasa después; documentación y CHANGELOG después de probar; cierre con la suite completa, compilación estricta, `avr_budget.sh`, `interop_test.sh` y `build_examples.sh`.

Orden: G7-1, G7-2, G7-3; después el bloque B; después E7-1 y E7-2.

## 7. Cómo reproducir

```
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
    audits/auditoria7-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes7
./probes7        # sondas 11, 2, 3, 4, 5, 7, 8, 9
./probes7 1      # termina con un informe de ASan: es el resultado esperado hoy
./probes7 6      # idem
```

Sondas: 1 y 11 `PollTable` (2.1) · 2 identificación por páginas (2.2) · 3 `accept()` (2.3) · 4 `setUnit()` (3.1) · 5 `Aggregator` (3.3) · 6 `serverId()` antiguo (3.4) · 7 tamaños (4.2) · 8 Gateway (4.5) · 9 reloj de `PollTable` (4.4).

## 8. Addendum — implementación (2026-12-03)

Los bloques A y B están implementados en esta rama, con un commit por
identificador (`G7-1` … `G7-10`), más `E7-1`/`E7-2`. Las sondas se actualizaron
a la API nueva (el reloj de `PollTable` pasó al constructor), así que ya no
terminan con informe de ASan en los casos corregidos:

| Sonda | Antes | Después |
|---|---|---|
| 1 | `stack-buffer-overflow` en `startBroadcast` | línea rechazada en `add()` (200 > 123); sin informe del sanitizador |
| 11 | línea aceptada, nunca funciona | rechazada en `add()` |
| 2 | 2001 peticiones en 1000 s, cliente bloqueado | 1 petición, `BadFrame`, cliente libre |
| 3 | 100000 conexiones aceptadas en un `task()` | 4 (`kMaxTcpClients`) |
| 4 | responde a 9 y 33 tras `setUnit(0)` | no responde a ninguna tras `setUnit(0)` ni `setUnit(250)` |
| 5 | `addHolding(0xFFFF, 2)` aceptado | `false` |
| 6 | desbordamiento del `Frame` | **sigue igual**: es un error del hook del usuario; la firma no puede impedirlo y queda documentada como obsoleta (decisión del propietario: solo documentación, sin `[[deprecated]]`) |
| 8 | 4 de 8 peticiones reenviadas | 8 de 8 |
| 9 | 1 petición sin reloj | igual en host; en Arduino el constructor exige reloj (`millis` por defecto) |

Política de desalojo TCP (MF-32), aprobada por el propietario al ejecutar este
plan: solo se desaloja una conexión inactiva más de `evictIdleMs` (30 s por
defecto); si no, la conexión nueva se rechaza y cuenta en `overrunErrors`.

Verificación final: **141** tests host (113 + 28), compilación estricta
`-Werror`, `avr_budget.sh`, `interop_test.sh` y **26/26** ejemplos.
