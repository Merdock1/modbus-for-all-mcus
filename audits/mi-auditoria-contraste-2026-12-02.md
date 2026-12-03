# Mi auditoría y contraste — 2026-12-02

- **Objeto:** `5.0.0-beta.2` + correcciones posteriores, árbol de trabajo local.
- **Informe contrastado:** `audits/ModbusForAllMCUs-contraste-auditorias-2026-12-02.md`.
- **Método:** ejecución de `auditoria5-probes.cpp` (23 sondas), sonda 1 con
  `audits/auditoria5-realip/Arduino.h`, lectura del código, suite host con
  ASan/UBSan, compilación estricta, presupuesto AVR, ejemplos e interop.

## Veredicto general

El informe del auditor es **correcto en casi todo**. Reproduje los defectos de
los bloques A, B y C. Las excepciones son las que el propio auditor señala:
MF-14 no se puede decidir sin hardware, MF-22 no es un defecto (lo confirmé con
tres pendientes y reentrada), la afirmación de `README` con `alpha.2` es falsa y
el límite 124 de FC15 no tiene efecto práctico porque el tamaño del PDU rechaza
antes 123 palabras.

La afirmación más importante es **MF-31**, y es mía también: la optimización O1
de beta.2 compartió el búfer de recepción con el `Frame` entregado y permitió
que una segunda trama sobrescribiera una ya validada. La sonda 27 lo reproducía
con `holding[7]=99`, una respuesta espuria y la petición real perdida. Está
corregida sin volver al búfer de 256 B.

## Contraste por hallazgo

| ID | Veredicto independiente | Estado tras la revisión |
|---|---|---|
| MF-31 | **Confirmado**; regresión de O1 | Corregido; `RtuPort::task()` y `AsciiPort::task()` no leen sobre una trama pendiente. Test en `test_rtu`. |
| MF-01 | **Confirmado** con semántica real de `IPAddress` | Corregido con `operator[]`; stub del host con unión de bytes real. Test IPv4. |
| MF-02 | **Confirmado** | Corregido: escritura parcial cierra servidor/cliente y suma `protocolErrors`. |
| MF-03 | **Confirmado** | Corregido: broadcast por `Client`, turnaround, rechazo de lectura y cola FIFO. |
| MF-04 | **Confirmado** | Corregido: `blocked_ = true` hasta begin correcto. Tests de begin/no begin. |
| MF-05 | **Confirmado** | Corregido: contador de overrun por diferencia; tests 0x14/0x0A. |
| MF-06 | **Confirmado** | Corregido con `RegisterBank::update()`; mapa ReadOnly actualizado por Aggregator y escritura remota sigue en 03. |
| MF-07 | **Confirmado** | Corregido: FC15 valida todo antes de escribir; backend no transaccional documentado. |
| MF-08 | **Confirmado** | Corregido: longitud exacta, datos de restart y delimitador ASCII. |
| MF-09 | **Confirmado y explotable** | Corregido: `AuthRequest`/`onAuthorizeRequest`; FC17 llama dos veces a hooks antiguos. |
| MF-10 | **Confirmado** | Corregido: cursor rotatorio; sonda 10 pasa de 200/0 a 199/1. |
| MF-11 | **Confirmado** | Corregido: `peer==0` no elige cliente. |
| MF-12 | **Confirmado** | Corregido: cruce multiregistro rechazado y `count()` de 32 bits. |
| MF-13 | **Confirmado** | Corregido: TX actualiza `lastByteUs_`; colisión pendiente cuenta overrun. |
| MF-14 | **No demostrado** | Sin cambio; pendiente de analizador lógico en hardware. |
| MF-15 | **Confirmado** | Corregido: CR sólo antes del delimitador final. |
| MF-16 | **Confirmado** | Corregido: argumentos inválidos fijan `InvalidArgument`. |
| MF-17 | **Confirmado como contrato indefinido** | Documentado: callback broadcast inmediato. No es corrupción. |
| MF-18 | **Confirmado por lectura** | Documentado en API: los punteros deben vivir hasta callback/timeout. |
| MF-19 | **Confirmado** | Documentado: `requests/responses` cuentan operaciones lógicas. |
| MF-20 | **Confirmado** | Corregido: TLS guarda el puerto real. |
| MF-21 | **Confirmado** | Campo muerto eliminado. |
| MF-22 | **No es defecto** | Confirmado: 3 pendientes + reentrada dan unidades/TID correctos. |
| MF-23 | **Confirmado** | README de ejemplos corregido: 0A en TCP, silencio en serie. |
| MF-24 | **Confirmado** | Hoja de ruta: falta estado/frescura por esclavo. |
| MF-25 | **De acuerdo** | Hoja de ruta: filtro de funciones peligrosas en Gateway. |
| MF-26 | **De acuerdo** | Hoja de ruta: reconexión es de la aplicación. |
| MF-27 | **De acuerdo** | ESP-IDF/RTOS nativo sigue ausente; documentado. |
| MF-28 | **Parcial, corregido en gran parte** | API, ARCHITECTURE, PROTOCOL y PLATFORMS a la par; ampliados AVR, TEST_MATRIX, STATUS y TLS. |
| MF-29/30 | **De acuerdo** | Rendimiento pendiente de medición; no tocar sin datos. |
| MF-32 | **De acuerdo** | Política de desalojo TCP sigue siendo hoja de ruta; no es corrupción. |

## Hallazgos propios adicionales

1. **El stub ocultaba MF-01.** El test de peer info pasaba con
   `192.168.1.50`, pero la unión real de los cores AVR/ESP almacena el primer
   octeto en el byte bajo. Sin la sonda con `auditoria5-realip` el defecto
   habría seguido invisible. El stub del repo ya usa la semántica real.
2. **MF-04 no era sólo código:** casi toda la suite construía `Server` y llamaba
   `task()` sin `begin()`. Ahora los tests usan un `StartedServer` explícito y
   hay pruebas separadas de “sin begin no responde” y “begin rechazado sigue
   bloqueado”.
3. **La corrección de MF-03 necesita una decisión de ruta:** un broadcast no
   tiene unidad de destino; se fuerza `unit=0` al reenviarlo, con independencia
   del mapeo de la ruta. Si el upstream no es serie, se descarta.
4. **Los bytes huérfanos de MF-02 son inevitables:** una escritura parcial ya
   puso N bytes en el socket. La única acción segura es cerrar; no se reintenta
   sobre el mismo stream.
5. **`onAuthorizeRequest` tiene prioridad sobre los hooks antiguos.** Si se
   instala, los antiguos no se invocan. Está documentado para evitar políticas
   duplicadas.
6. **`update()` es sólo para el propietario.** Ignora ReadOnly, bloqueo global y
   validador; no debe usarse en el camino PDU. Aggregator comprueba su retorno.
7. **Queda una limitación física de RTU:** dos tramas completas sin hueco t3.5
   no se pueden separar con una UART por polling; se descartan por CRC. Está
   documentada en PROTOCOL.

## Verificación ejecutada

| Comprobación | Resultado |
|---|---|
| `pio test -e native` + `native-transport` | **107/107** con ASan/UBSan |
| Compilación estricta `-Werror` | OK |
| `scripts/avr_budget.sh` | 660 B servidor RTU, 979 B cliente, 672 B ASCII server, 991 B ASCII client; `Pdu::process` 90 B |
| Sondas 1–27 | MF-31, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 15, 16, 20, 27 corregidos; MF-14/22/24/28/32 con la lectura indicada |
| Ejemplos | 20/20 (matriz completa) |
| Interop | `INTEROP OK` |

## Decisiones que siguen siendo del propietario

1. **MF-32:** aceptar el desalojo de conexiones con un tiempo mínimo de
   inactividad y prioridades, o dejarlo como está.
2. **MF-25:** bloqueo por defecto de FC08/0x0001 y 0x0004 en Gateway.
3. **MF-24:** API de frescura/estado por esclavo del Aggregator.
4. **MF-27:** ESP-IDF nativo vs Arduino como componente; hooks RTOS.
5. **TLS:** rol X.509 automático, servidor ESP32 y handshake OpenSSL.
6. **Hardware:** placas disponibles para cerrar MF-14 y las pruebas reales.

## Addendum 2026-12-03 — instrucción `onWrite`

Se implementó la instrucción aprobada `Server::onWrite`:

- aviso una vez por escritura aceptada de FC05/06/0F/10/16/17, después de la
  respuesta y con `(Area, primera dirección, cantidad)`;
- no avisa en rechazos, listen-only, FC15, `bank.write/update` ni Aggregator;
- interruptor `MODBUS_ENABLE_ON_WRITE` (por defecto 1; 0 elimina API, puntero,
  contexto y llamada);
- coste medido en Uno: **676 B RAM / 10670 B flash** con 1 y **672 B / 10440 B**
  con 0 (+4 B RAM, +230 B flash);
- 8 tests nuevos y ejemplo `RtuServerOnWrite`.
- V-1 (evento 00 de restart en FC08/01), V-2 (documentación de ruta/cola del
  broadcast) y V-3 (ASCII conserva la segunda trama) también cerrados; las
  sondas 6-5 y 6-6 lo confirman.

Con esto la suite queda en **107/107** y la matriz en **20/20**.

## Addendum 2026-12-03 (segundo) — ejemplo y ratificación

- E-1: los ejemplos serie documentan `MB_DE_PIN = -1` (módulo con dirección
  automática) frente a un GPIO para MAX485; los gateways y el agregador usan
  defines con nombre.
- E-3: los cuatro clientes usan `millis()`, callback, comprobación de retorno y
  LED de resultado; ningún `loop()` contiene `delay()`.
- E-4: `setup()` y `loop()` de los ejemplos tienen comentarios por paso.
- E-5: tabla de esperas de transmisión (t3.5, DE/RE y `flush()`) en
  `docs/PROTOCOL.md` y su traducción.
- Ratificados por el propietario: `update()`, `onAuthorizeRequest()`, `count()`
  de 32 bits y callback de broadcast inmediato.
