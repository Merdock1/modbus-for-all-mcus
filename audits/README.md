# Auditorías

Este directorio guarda **lo que se publica** de la auditoría: los informes del
editor, las sondas y los prototipos.  Los informes del auditor **no se publican**:
viven en `local/audits/` (ver `CONTRIBUTING.md` y la nota al final).

## Informes publicados

| Fecha | Archivo | Qué contiene |
|---|---|---|
| 2026-12-05 | `ModbusForAllMCUs-informe-sesion-2026-12-05.md` | cambios, mediciones, evidencia y lo abierto |
| 2026-12-05 | `ModbusForAllMCUs-respuesta-auditoria9-2026-12-05.md` | respuesta a A9-1…A9-7 |

Cada informe del auditor lleva uno de estos como respuesta; el informe en sí queda
en `local/audits/`.

## Material de la sesión de banco

| Archivo | Qué es |
|---|---|
| `auditoria8-probes.cpp` | sonda del auditor para R8-1; se compila y ejecuta |
| `prototipo-RtuPort-recepcion.diff` | prototipo de R8-1, aplicado en `62da80c` |
| `prototipo-TcpPort-desconexion.diff` | prototipo de A9-2 |
| `hw/` | batería del auditor, simulador de host y `run_bench.sh` |

La evidencia cruda de las corridas **no está en el repositorio**: los archivos de
entorno llevan números de serie USB y una MAC, así que `run_bench.sh` los escribe
en `local/bench-results/`, fuera de git.

## Estado de los hallazgos

| ID | Hallazgo | Estado |
|---|---|---|
| R8-1 | recepción RTU si `loop()` tarda más de un carácter | **corregido y confirmado en placa** (36/36, 200/200) |
| E-1 | `SERIAL_8E1` truncado en ARM | corregido |
| A9-1 | clave privada versionada | corregido, CA regenerada |
| A9-2 / B-2 | reset con trama partida | corregido, con prueba de host nueva |
| A9-3 | límite del `loop()` mal documentado | corregido |
| A9-4 | la matriz decía más de lo medido | corregido en los dos idiomas |
| A9-5 | cifras y traducciones | cifras al día |
| A9-6 | el editor tocó la herramienta del auditor | no se repite |
| A9-7 | orden y limpieza | corregido |
| A10-1 | `disconnects` costaba 4 B en cada puerto | corregido: vive en `TcpServerPort` |
| A10-2 | campos muertos en `AsciiPort` | corregido: 8 B recuperados |
| A10-3 | faltaba la prueba de host de A9-2 | añadida, falla sin la corrección |
| A10-4 | `s3_rtu_master` sin terminar | limpiado |
| A10-5 | el control de claves no veía una clave junto a `REPLACE_ME` | corregido: se decide por bloque |
| B-1 | pasarela pierde ~1/1000 | cerrado: 0 perdidas en 4781 |

## Qué queda sin archivo de resultado

La lista de pendientes de la auditoría 10, para no perderla de vista:

- maestro en placa con más de una función (`s3_rtu_master` sólo lee FC03);
- Nano de maestro contra la PC;
- ASCII en placa;
- ESP32 a 115200 con tramas largas (R8-2);
- latencia TCP y `setNoDelay` en la pasarela.

## Los informes del auditor

No se publican: registran el método de revisión, opiniones sobre terceros y datos
del banco.  Están en `local/audits/`, que no está versionado.  Lo que un usuario
necesita —qué se corrigió y cuándo— está aquí y en `CHANGELOG.md`.
