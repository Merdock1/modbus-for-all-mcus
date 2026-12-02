# Modbus for All MCUs — Tercera auditoría

- **Fecha:** 2026-12-01 (segunda pasada del día)
- **Estado auditado:** rama `main`, último commit `fix(reaudit-r5-r6): APP event bytes, NAK/busy/overrun counters, final budgets` (4 commits desde la re-auditoría)
- **Documentos previos:** auditoría (2026-11-30), requisitos y plan (2026-11-30), re-auditoría (2026-12-01), todos en `audits/`
- **Fuente normativa:** PDF de `docs/modbus/` (APP, SL, TCP, SEC, CONF)

## 1. Veredicto

**No queda ningún hallazgo crítico ni alto abierto. Se cierra la Fase 0 (seguridad de memoria) y se da por cumplido lo que la re-auditoría exigía como bloqueante.**

Los 11 hallazgos R1–R11 de la re-auditoría están corregidos y verificados con ejecución. De los 36 hallazgos originales quedan 24 cerrados, 3 parciales y 9 abiertos, todos de prioridad media o baja.

El núcleo serie y TCP ya es coherente con la norma en lo que implementa. **La librería todavía no cumple los requisitos del propietario en tres frentes**, que son el trabajo que sigue:

1. **Documentación bilingüe (RQ-5):** el español sigue siendo un resumen (5 kB contra 28 kB) y no hay registro de cambios en español.
2. **TLS (RQ-1):** experimental, sin rol, sin servidor en ESP32 y sin ningún *handshake* probado.
3. **Opciones restantes del protocolo y API (RQ-2, RQ-4):** ver §5.

Esta ronda encontró **un defecto nuevo de prioridad media** (S1) y cinco observaciones menores.

## 2. Cómo se verificó

| Método | Resultado |
|---|---|
| Suite del proyecto | `native`: 53/53. `native-transport`: 13/13. Total **66/66** con ASan/UBSan |
| Tests previos | Los 59 nombres anteriores siguen presentes; 7 nuevos |
| Sondas anteriores | 27 re-ejecutadas (18 de la auditoría inicial y 9 de la re-auditoría) |
| Sondas nuevas | 2 (números 40 y 41); fuente en `audits/auditoria3-probes.cpp` |
| Compilación estricta | `-Werror` en `core/`, `services/` y `transport/`: **0 errores** |
| `scripts/avr_budget.sh` | Ejecutado, pasa. Ahora incluye ASCII |
| Ejemplos en Uno | `RtuServer`, `RtuClient`, `AsciiServer`, `AsciiClient` compilados y medidos |
| Lectura | Diff completo de `src/`, documentación, ejemplos y CI |

**No verificado:** compilación para ESP32, ESP8266 y STM32 (la cifra "19/19 ejemplos" de `STATUS.md` es del editor); nada en hardware; ningún *handshake* TLS.

Marcas: **[V]** verificado con ejecución · **[L]** lectura de código.

## 3. Hallazgos de la re-auditoría (R1–R11)

| ID | Estado | Evidencia |
|---|---|---|
| R1 ASCII desborda `pdu` | **Cerrado** [V] | Sonda 30: 253 aceptado, 254 rechazado |
| R2 ASCII no entra en Uno | **Cerrado** [V] | Decodificador al vuelo. `AsciiServer` 1057 B, `AsciiClient` 1234 B de 2048 |
| R3 FC08/03 invertido | **Cerrado** [V] | Sonda 37: eco exacto `:010800032400D0`; después acepta tramas terminadas en `$` y rechaza las terminadas en LF |
| R4 Modo escucha | **Cerrado** [V] | Sonda 31: 0 respuestas a FC03, FC08/00 y FC08/01; responde tras el reinicio |
| R5 FC0B / FC0C | **Cerrado con observación** [V] | Sonda 33: el contador sube con los mensajes correctos y no con la excepción; bytes de evento `80`/`40`/`41` con el más reciente primero. Ver S2 |
| R6 Contadores | **Cerrado** [V] | Sonda 32: 0B cuenta la trama de otra unidad, 0C = 1 tras un CRC inválido |
| R7 Broadcast no autorizado | **Cerrado** [V] | Sonda 34: 0 tramas al bus |
| R8 Broadcast y *turnaround* | **Cerrado** [V] | Sonda 35: ambos casos rechazados |
| R9 Hooks y códigos 05/06/08 | **Cerrado con observación** [V] | Sonda 38: `98 06`. Ver S6 |
| R10 `-Werror` en `transport/` | **Cerrado** [V] | 0 errores; el CI ahora lo aplica |
| R11 `lastError()` sin *slot* | **Cerrado** [L] | Devuelve `Busy` |

## 4. Hallazgos originales (36)

**Cerrados en esta ronda:** A7 (con R8), A9 (con R4–R6), A11 (regular hasta 0x06 y *stream* extendido devuelven lo correcto, sonda 36; queda S3), M1 (FC 0 y ≥ 0x80 sin respuesta, sonda 19).

**Parciales:**

| ID | Qué falta |
|---|---|
| M2 | Medición de t3.5 en el *polling*; `delay(100)` en los ejemplos de cliente; t1.5 |
| M5 | El valor por defecto pasó de 0 a 1, pero un `Server` serie creado con unidad 0 sigue respondiendo a cualquier dirección (sonda 41) y no se valida 1–247 |
| N4 | FC08/01 no limpia el contador de eventos ni, con `FF 00`, el registro; no anota el evento `00` de reinicio (sonda 41) |

**Abiertos (sin cambios):** M3 (envío bloqueante), M4 (los ejemplos RTU siguen en 8N1; los ASCII ya usan 7E1), M8 (capacidad en `serverId`; FC07 sin hooks), M9 (`RegisterBank`, depende de D-2), N1 (respuesta tardía en RTU), N3 (FC14/15 sin validar archivo y registro), N5 (callback dentro de `submit`), N6 (*timeout* único), N7 (orden de campos en FC11).

**Total:** 24 cerrados · 3 parciales · 9 abiertos.

## 5. Hallazgos nuevos

### Medio

**S1 — `AsciiPort` pierde las dos tramas si llega una segunda antes de consumir la primera [V].** El decodificador nuevo usa el mismo `Frame` para la trama en curso y para la pendiente de entrega. Si en una sola llamada a `task()` hay dos tramas completas en el buffer serie, el `:` de la segunda borra la primera, y al terminar la segunda se descarta por "ya hay una pendiente". Sonda 40: se entrega una trama de tamaño 0 y `framingErrors = 1`; ninguna de las dos tramas válidas llega al servidor. En un bus con varios esclavos y un `loop()` lento, la petición propia que sigue a la respuesta de otro esclavo se pierde. Es una regresión respecto de la versión anterior, que entregaba la primera. **Corrección:** mientras haya una trama pendiente, no iniciar otra (ignorar hasta que se consuma y contar `overrunErrors`), o mantener un `Frame` de entrega separado en las placas que tengan RAM.

### Bajos

| ID | Hallazgo | Evidencia |
|---|---|---|
| S2 | FC0B y FC0C se cuentan a sí mismos en el contador de eventos. APP §6.9: no se incrementa por "fetch event counter commands" | [V] sonda 33: 3 → 4 → 5 |
| S3 | El nivel de conformidad de FC2B/0E sigue fijo en `0x81` aunque el servidor ya entrega objetos regulares y extendidos. Debe calcularse: `0x81`, `0x82` u `0x83` según lo que la aplicación registre (APP §6.21) | [V] sonda 36 |
| S4 | Resto de M5 y N4 (ver tabla de parciales) | [V] sonda 41 |
| S5 | En ATmega328P, FC08, FC0B, FC0C y FC2B quedan desactivados por defecto y responden excepción 01. Es una decisión válida y está bien documentada en `docs/PLATFORMS.md`, pero sólo en inglés, y el propietario debe saber que "todas las opciones" (RQ-2) no aplica al Uno/Nano salvo que se reactiven con las macros | [L] |
| S6 | Un hook que devuelve `ServerNak` produce la excepción `07`. Ese código no figura en la tabla de APP §7 (V1.1b3 lista 01, 02, 03, 04, 05, 06, 08, 0A, 0B); es del protocolo heredado. Documentarlo como heredado o quitarlo | [L] |

### Documentación y proceso

Corregido respecto de la ronda anterior: `STATUS.md` ya dice "audit not closed" y detalla lo reabierto; *Known gaps* del `CHANGELOG` coherente; `ARCHITECTURE.md` reescrito y acorde al código; todos los ejemplos con bloque `USER SETTINGS` y cabecera explicativa; `library.properties` sin promesa de TLS; `docs/PLATFORMS.md` nuevo con niveles por placa; umbral de RAM en `build_examples.sh`.

Pendiente:

- **Español sin paridad:** `docs/es/` sólo cambió `AVR.md`. No hay versión en español de `ARCHITECTURE`, `PLATFORMS`, `TEST_MATRIX` ni `CHANGELOG`.
- **Idioma de los ejemplos:** las cabeceras nuevas de los sketches están en español. El requisito es inglés como idioma principal; lo coherente es comentario en inglés en el código y traducción en la documentación (decisión D-7).
- **Cifras desactualizadas:** `PLATFORMS.md` dice `MODBUS_MAX_PENDING=4` (el código usa 2 en AVR); la cabecera de `RtuClient.ino` dice ~1564 B (medido: 1470).
- **`STATUS.md`** conserva una sección titulada "Audit closure" escrita por el editor. El estado de cierre lo fijan los informes de `audits/`.
- **Ejemplos de cliente:** siguen sin mostrar el valor leído ni el error, y con `delay(100)`.
- **CI:** PlatformIO sigue fijado en 6.2.0.
- **Proceso:** esta vez el editor corrigió sólo lo pedido y en el orden pedido, sin agregar funciones. Así debe seguir.

## 6. Estado frente a los requisitos del propietario

| Req. | Estado | Falta |
|---|---|---|
| RQ-1 Transportes | RTU, ASCII y TCP: funcionales y sin críticos. TLS: experimental | S1; TLS completo (Fase 5 del plan) |
| RQ-2 Todas las opciones | Funciones públicas, diagnóstico, eventos, identificación y los códigos de excepción: implementados | Hook MEI para 2B/0D; códigos de usuario 65–72 y 100–110; formato serie configurable y t1.5; agregador para las cuatro áreas con indicador de calidad; S2, S3 |
| RQ-3 Norma oficial | Cumplida en lo implementado, salvo lo listado | Parciales y abiertos de §4 |
| RQ-4 Para humanos | Mejoró: ejemplos explicados, arquitectura al día | La API sigue devolviendo `bool`; sin referencia de API ni comentarios Doxygen; ejemplos de cliente sin salida |
| RQ-5 Inglés + español | Sin avance real | Paridad completa y verificada en CI |
| RQ-6 Cambios documentados | `CHANGELOG.md` correcto y con IDs | `CHANGELOG.es.md` |
| RQ-7 Todas las MCU | Uno/Nano medido y dentro de presupuesto para RTU y ASCII | Mega, STM32 con Ethernet, RP2040, UNO R4 en la matriz; pruebas en hardware |
| RQ-8 Roles | Respetado en esta ronda | — |

## 7. Qué sigue

1. **S1** con su test (dos tramas en una sola llamada a `task()`), y los bajos S2, S3, S4 y S6. Son cambios chicos.
2. **Cerrar la Fase 1:** M2, M3, M4, M8, N1, N3, N5, N6, N7. Cada uno con test de contenido.
3. **Decisiones del propietario pendientes** (D-1 a D-7 del documento de requisitos). D-2 (`RegisterBank`) y D-7 (idioma de comentarios) condicionan los pasos siguientes. D-1 (ASCII) quedó resuelto de hecho: está implementado.
4. **Fase 2 — API:** resultados con motivo en lugar de `bool`, configuración con nombres, formato serie.
5. **Fase 6 adelantada — documentación bilingüe:** es el requisito con mayor atraso; conviene no dejarlo para el final.
6. **Fase 5 — TLS:** empezar por completar `docs/TLS.md` con evidencia por placa antes de escribir más código.
7. **Pruebas en hardware:** ninguna de las tres auditorías reemplaza un Uno, un ESP32 y un adaptador RS-485 reales.

## Anexo — Sondas nuevas

Fuente: `audits/auditoria3-probes.cpp` (incluye todas las anteriores). Compilar desde la raíz del repositorio:

```bash
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs audits/auditoria3-probes.cpp \
    src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes3
./probes3 <n>
```

| Sonda | Hallazgo | Salida actual | Salida esperada |
|---|---|---|---|
| 40 | S1 | `delivered unit=1 size=0`; `frames delivered=1 framingErrors=1` | Se entrega la primera trama completa (`01 03 00 00 00 01`); la segunda se descarta y se cuenta, o se entregan las dos |
| 41, línea 1 | S4 / M5 | Servidor serie con unidad 0: petición a la unidad 77 respondida (1) | `begin()` rechaza la unidad 0 en puerto serie, o no responde |
| 41, línea 2 | S4 / N4 | FC0C tras FC08/01 con `FF 00`: contador de eventos 3, registro con 7 bytes | Contador 0 y registro con un único evento `00` |
| 33 | S2 | Contador 3, luego 4 tras un FC0B y una excepción, luego 5 | 3, 3, 3 |
| 36 | S3 | Conformidad `81` en todos los casos | `83` si hay objetos extendidos; `82` si sólo regulares |
