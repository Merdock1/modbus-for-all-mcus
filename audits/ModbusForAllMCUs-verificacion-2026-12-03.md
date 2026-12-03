# Modbus for All MCUs — Verificación de las correcciones del contraste

- **Fecha:** 2026-12-03
- **Código verificado:** `5.0.0-beta.2` más la sección `[Unreleased] — audit-5 contrast` del `CHANGELOG.md` (árbol de trabajo local; el auditor no lee `.git`).
- **Informe verificado:** `audits/ModbusForAllMCUs-contraste-auditorias-2026-12-02.md` y la respuesta del editor `audits/mi-auditoria-contraste-2026-12-02.md`.
- **Autor:** auditor (Claude). No modifica código fuente.
- **Sondas:** `audits/auditoria5-probes.cpp` (las mismas de la ronda anterior, sin cambios) y `audits/auditoria6-probes.cpp` (nuevas, para efectos secundarios de las correcciones).

## 1. Resultado

**Los cinco bloqueantes del bloque A están corregidos, y también todo el bloque B y el bloque C.** Lo comprobé ejecutando sobre el código nuevo las mismas sondas que antes reproducían cada defecto, y leyendo el diff completo de `src/`. No encontré regresiones. Quedan tres observaciones menores (§4) y la hoja de ruta, que no cambió.

La respuesta del editor (`mi-auditoria-contraste`) es exacta: sus afirmaciones de "corregido" coinciden con lo que medí. Una diferencia sin importancia: su tabla da 660 B para el servidor RTU y `docs/STATUS.md` dice 672 B; ambos son ciertos (660 B en el programa mínimo de `avr_budget.sh`, 672 B en el ejemplo `RtuServer`).

Nada de esto se probó en hardware real.

## 2. Verificaciones generales

| Verificación | Antes (beta.2) | Ahora |
|---|---|---|
| `pio test -e native` (ASan/UBSan) | 64/64 | **76/76** |
| `pio test -e native-transport` | 15/15 | **23/23** |
| Compilación estricta `-Werror` | sin errores | sin errores |
| `scripts/avr_budget.sh` | RTU 652/979 B, ASCII 663/990 B | RTU 660/979 B, ASCII 672/991 B; pila `Pdu::process` 90 B |
| `scripts/interop_test.sh` | OK | OK |
| `scripts/build_examples.sh` | 19/19 | 19/19 (Uno `RtuServer` 672 B, `RtuClient` 979 B) |

El costo en RAM de todas las correcciones en un Uno es de 8 a 9 bytes.

## 3. Estado por hallazgo

Sonda = número en `auditoria5-probes.cpp`, salvo las marcadas `6-n`, que son de `auditoria6-probes.cpp`.

| ID | Antes | Ahora | Estado |
|---|---|---|---|
| MF-31 | `holding[7]=99`, respuesta espuria, petición perdida | `holding[7]=0`, sin respuesta espuria, `holding[1]=5` (sonda 27). Además, dos peticiones separadas 6 ms con `loop()` lento se atienden las dos, sin errores de CRC (6-2) | **Cerrado** |
| MF-02 | socket abierto con bytes huérfanos | socket cerrado con 3, 7 y 9 bytes aceptados (2); mismo cambio en `TcpClientPort` y `TlsClientPort` (leído) | **Cerrado** |
| MF-03 | broadcast sale con unicast pendiente; sin turnaround; reenvía FC03 | diferido hasta que termina el unicast; el segundo broadcast sale 100 ms después; FC03 no se reenvía (3, 6-1) | **Cerrado** |
| MF-01 | `50.1.168.192` con semántica real | `192.168.1.50` con el stub real y con el del repo, que ahora usa la misma unión de bytes (1) | **Cerrado** |
| MF-09 | FC17 escribía fuera de la política | hook nuevo `onAuthorizeRequest`: FC10 que cruza el límite → excepción 01 y banco intacto; FC17 con escritura en 20 → 01. Hooks antiguos: FC17 se evalúa dos veces y se rechaza (9, 6-3) | **Cerrado** |
| MF-04 | respondía sin `begin()` | no responde; `Aggregator::begin()` arranca su servidor (4, 6-7) | **Cerrado** |
| MF-05 | contador volvía a 5 | queda en 0 tras 0x14 y tras 0x0A (5) | **Cerrado** |
| MF-06 | mapa de solo lectura no se actualizaba | se actualiza con bloque `ReadOnly` y con `setReadOnly(true)`; `update()` rechaza direcciones fuera del bloque; FC06 remoto sigue en 03 (6, 6-4) | **Cerrado** |
| MF-07 | 1 escritura antes del rechazo | 0 escrituras; fallo del backend documentado como no transaccional (7) | **Cerrado** |
| MF-08 | aceptaba longitud, dato y delimitadores inválidos | excepción 03 en los seis casos; dato `0000` conserva el registro (8). Ver V-1 | **Cerrado**, con V-1 |
| MF-10 | A=200, B=0 | A=199, B=1 (B solo tenía una petición) (10) | **Cerrado** |
| MF-11 | 11 bytes a un cliente ajeno | `send()` falso, 0 bytes (11) | **Cerrado** |
| MF-12 | escritura daba la vuelta; `count()`=14464 | rechazada; `count()`=80000 (12) | **Cerrado** |
| MF-13 | 100 µs entre envíos; overrun como framing | 4060 µs entre envíos (t3.5 ≈ 4010); la segunda trama ya no se pierde (13) | **Cerrado** |
| MF-15 | aceptaba CR intercalado | rechazado en ambos casos (15). Ver V-3 | **Cerrado** |
| MF-16 | `lastError()` = ok | `InvalidArgument` (16) | **Cerrado** |
| MF-17, 18, 19 | sin documentar | documentados en `docs/API.md` y `docs/es/API.md` | **Cerrado** (documentación) |
| MF-20 | puerto 802 fijo | 1502 (20) | **Cerrado** |
| MF-21 | campo muerto | eliminado | **Cerrado** |
| MF-23 | README decía 02 | README corregido; el código responde `0A` (23) | **Cerrado** |
| MF-28 | cuatro archivos resumidos | `docs/es/TEST_MATRIX.md` 701 → 3116 B, `STATUS.md` 2656 → 4652 B, `AVR.md` 998 → 2412 B, `TLS.md` 3529 → 4560 B | **Cerrado** |
| `docs/STATUS.md` | "no critical/high open" | "audit-5 fixes (pending external re-audit)" | **Cerrado** |
| MF-22 | no era defecto | sigue correcto (22) | Sin acción |
| MF-14, 24, 25, 26, 27, 29, 30, 32 | hoja de ruta | sin cambios, como corresponde (24, 26) | Abiertos (hoja de ruta) |

## 4. Observaciones nuevas (menores)

- **V-1 — FC08/0x0001 con dato `0000` no registra el evento de reinicio.** La especificación (APP V1.1b3 §6.12, "Remote device Initiated Communication Restart") dice que el byte de evento `00` se agrega al registro existente en modo "continue on error" y que en el otro modo se agrega y se borra el resto. Hoy solo se agrega con `FF00` (sonda 6-5: con `0000` el evento más nuevo sigue siendo `0x40`). Corrección: llamar a `addEvent(0x00)` en los dos casos. Conformidad, prioridad baja.
- **V-2 — El broadcast del Gateway exige una ruta para la unidad 0 y eso no está documentado.** Sin `addRoute(0, x)` el broadcast se descarta en silencio (6-1). `docs/API.md` solo dice "Broadcast is forwarded". Documentar el requisito, y que los broadcasts que no entran en la cola (capacidad 4) se descartan sin aviso (6-1: de 8 encolados se entregan 4). Documentación, prioridad baja.
- **V-3 — ASCII descarta la segunda trama si ya estaba completa en el buffer.** Con dos tramas ASCII ya recibidas, se entrega la primera y la segunda se pierde, contada como overrun (6-6). Es comportamiento anterior, no una regresión, pero ahora queda desparejo con RTU, que desde MF-31 conserva la siguiente. Recomendación: dejar los bytes posteriores al delimitador sin leer en vez de vaciarlos. Prioridad baja.
- Nota: el parser ASCII ahora rechaza una trama terminada solo en LF, sin CR (6-6). Es correcto según la especificación, pero puede dejar fuera equipos tolerantes; conviene mencionarlo en `docs/PROTOCOL.md`.

## 5. Proceso

Las reglas del informe anterior pedían confirmación del propietario antes de cambiar la API pública. El editor implementó sin esa confirmación `RegisterBank::update()` (MF-06), `onAuthorizeRequest` con doble llamada a los hooks antiguos (MF-09), `count()` de 32 bits (MF-12) y el callback de broadcast inmediato documentado (MF-17). En los cuatro casos eligió la opción que el auditor recomendaba y la documentó, así que no hay nada que deshacer; falta solo que el propietario las ratifique. Es la tercera vez que ocurre (antes D-2 y D-7).

La etiqueta de versión no se tocó y `STATUS.md` ya no afirma que no hay pendientes; ambas cosas son correctas.

## 6. Qué sigue

1. Ratificación del propietario de los cuatro cambios de API de §5.
2. V-1, V-2 y V-3, cada uno con su test.
3. Con eso, el núcleo RTU/ASCII/TCP no tiene hallazgos de severidad alta o media abiertos conocidos por el auditor. El siguiente paso de mayor valor ya no es otra auditoría de código sino **pruebas en hardware** (Uno + ESP32 + adaptador USB–RS-485 y un analizador lógico para MF-14), que es lo único que nunca se hizo.
4. Sin cambios en la hoja de ruta: calidad de dato en Aggregator (MF-24), filtro de funciones en Gateway (MF-25), política de desalojo TCP (MF-32), TLS según la especificación de seguridad, ESP-IDF/RTOS (MF-27) y el nivel "fácil" de la API.

## 7. Cómo reproducir

```
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
    audits/auditoria6-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes6
./probes6
```

Sondas de `auditoria6-probes.cpp`: 1 Gateway broadcast diferido (MF-03, V-2) · 2 RTU tramas consecutivas (MF-31) · 3 autorización por rango (MF-09) · 4 `update()` (MF-06) · 5 evento de reinicio (V-1) · 6 ASCII (MF-15, V-3) · 7 `begin()` en Aggregator (MF-04).
