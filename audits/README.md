# Auditorías

Todos los informes del directorio, en orden cronológico.  **Autoría:** el auditor
(Claude) escribe los informes de auditoría y de instrucción; el agente editor
escribe los informes de sesión y las respuestas.  El propietario **aprueba** las
instrucciones de cambio de API, pero no escribe los informes.

## Planificación y auditorías

| Fecha | Archivo | Autor | Qué contiene |
|---|---|---|---|
| 2026-11-30 | `ModbusForAllMCUs-requisitos-y-plan-2026-11-30.md` | auditor | requisitos y plan inicial |
| 2026-11-30 | `ModbusForAllMCUs-auditoria-2026-11-30.md` | auditor | primera auditoría |
| 2026-12-01 | `ModbusForAllMCUs-auditoria3-2026-12-01.md` | auditor | tercera auditoría |
| 2026-12-01 | `ModbusForAllMCUs-reauditoria-2026-12-01.md` | auditor | reauditoría, hallazgos R1–R11 |
| 2026-12-02 | `ModbusForAllMCUs-auditoria-integral-2026-12-02.md` | auditor | auditoría integral |
| 2026-12-02 | `ModbusForAllMCUs-contraste-auditorias-2026-12-02.md` | auditor | contraste de la anterior |
| 2026-12-02 | `mi-auditoria-contraste-2026-12-02.md` | auditor | contraste de hallazgos MF |
| 2026-12-03 | `ModbusForAllMCUs-contraste-informe-gemini-2026-12-03.md` | auditor | contraste del informe externo |
| 2026-12-03 | `ModbusForAllMCUs-verificacion-2026-12-03.md` | auditor | verificación de la ronda G7 |
| 2026-12-05 | `ModbusForAllMCUs-pruebas-hardware-2026-12-05.md` | auditor | batería propia y revisión de las del editor (H-1…H-7) |
| 2026-12-05 | `ModbusForAllMCUs-recepcion-rtu-y-banco-2026-12-05.md` | auditor | **hallazgo R8-1** |
| 2026-12-05 | `ModbusForAllMCUs-resultados-banco-2026-12-05.md` | auditor | resultados del banco (B-1, B-2, B-3) |
| 2026-12-05 | `ModbusForAllMCUs-auditoria9-2026-12-05.md` | auditor | **auditoría 9** (A9-1…A9-7) |

## Instrucciones de cambio de API

Aprobadas por el propietario; escritas por el auditor.

| Fecha | Archivo | Qué pide |
|---|---|---|
| 2026-12-03 | `ModbusForAllMCUs-instruccion-ajustes-api-2026-12-03.md` | ajustes de API |
| 2026-12-03 | `ModbusForAllMCUs-onWrite-2026-12-03.md` | `Server::onWrite` |
| 2026-12-03 | `ModbusForAllMCUs-instruccion-capa-facil-2026-12-03.md` | capa fácil |
| 2026-12-03 | `ModbusForAllMCUs-contraste-variables-nombradas-2026-12-03.md` | variables con nombre |
| 2026-12-03 | `ModbusForAllMCUs-mejoras-y-simplificacion-2026-12-03.md` | mejoras y simplificación |
| 2026-12-03 | `ModbusForAllMCUs-licencia-y-creditos-2026-12-03.md` | licencia y créditos |
| 2026-12-03 | `ModbusForAllMCUs-ejemplos-2026-12-03.md` | revisión de ejemplos |
| 2026-12-03 | `ModbusForAllMCUs-referencia-simplemodbusng-2026-12-03.md` | referencia de otra librería |
| 2026-12-05 | `ModbusForAllMCUs-instruccion-tcp-y-maestro-2026-12-05.md` | TCP y maestro |

## Informes del editor

| Fecha | Archivo | Qué contiene |
|---|---|---|
| 2026-12-05 | `ModbusForAllMCUs-informe-sesion-2026-12-05.md` | cambios, mediciones, evidencia y lo abierto |
| 2026-12-05 | `ModbusForAllMCUs-respuesta-auditoria9-2026-12-05.md` | respuesta a A9-1…A9-7 |

## Material de la sesión de banco

| Archivo | Qué es |
|---|---|
| `auditoria8-probes.cpp` | sonda del auditor para R8-1; se compila y ejecuta |
| `prototipo-RtuPort-recepcion.diff` | prototipo de R8-1, aplicado en `62da80c` |
| `prototipo-TcpPort-desconexion.diff` | prototipo de A9-2, aplicado en `ffe5d21` |
| `hw/` | batería del auditor, simulador de host y `run_bench.sh` |

La evidencia cruda de las corridas **no está en el repositorio**: los archivos de
entorno llevan números de serie USB y una MAC, así que `run_bench.sh` los escribe
en `local/bench-results/`, fuera de git.

## Estado de los hallazgos

| ID | Hallazgo | Estado |
|---|---|---|
| R8-1 | recepción RTU si `loop()` tarda más de un carácter | **corregido**, con regresión |
| E-1 | `SERIAL_8E1` truncado en ARM | **corregido** |
| A9-1 | clave privada versionada | **corregido**, CA regenerada |
| A9-2 / B-2 | reset con trama partida | **corregido**: 30/30 |
| A9-3 | límite del `loop()` mal documentado | **corregido** |
| A9-4 | la matriz decía más de lo medido | **corregido** |
| A9-5 | cifras y traducciones | **cifras corregidas**; traducciones al día |
| A9-6 | el editor tocó la herramienta del auditor | **no se repite** |
| A9-7 | orden y limpieza | **corregido** |
| B-1 | pasarela pierde ~1/1000 | **cerrado**: 0 perdidas en 4781 |
| A9-3 (pendiente) | confirmar R8-1 en placa con `loop()` lento | pendiente de hardware |
