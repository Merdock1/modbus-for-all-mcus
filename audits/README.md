# Auditorías

Informes en orden cronológico.  Los del auditor (Claude) no modifican código; los
del editor responden con mediciones.

| Fecha | Archivo | Autor | Qué contiene |
|---|---|---|---|
| 2026-12-03 | `ModbusForAllMCUs-instruccion-ajustes-api-2026-12-03.md` | propietario | instrucciones de cambio de API |
| 2026-12-03 | `ModbusForAllMCUs-contraste-informe-gemini-2026-12-03.md` | auditor | contraste de un informe previo |
| 2026-12-05 | `ModbusForAllMCUs-pruebas-hardware-2026-12-05.md` | auditor | batería propia y revisión de las del editor (H-1…H-7) |
| 2026-12-05 | `ModbusForAllMCUs-recepcion-rtu-y-banco-2026-12-05.md` | auditor | **hallazgo R8-1** y ejecución del banco |
| 2026-12-05 | `ModbusForAllMCUs-resultados-banco-2026-12-05.md` | auditor | resultados del banco (B-1, B-2, B-3) |
| 2026-12-05 | **`ModbusForAllMCUs-informe-sesion-2026-12-05.md`** | **editor** | **respuesta: cambios, mediciones, evidencia y lo abierto** |

## Material de la sesión de banco

| Archivo | Qué es |
|---|---|
| `auditoria8-probes.cpp` | sonda del auditor para R8-1; se compila y ejecuta |
| `prototipo-RtuPort-recepcion.diff` | prototipo de la corrección R8-1, aplicado en `62da80c` |
| `hw/` | batería del auditor, simulador de host y `run_bench.sh` |
| `hw/results/` | evidencia cruda de cada corrida del banco |

## Estado de los hallazgos

| ID | Hallazgo | Estado |
|---|---|---|
| R8-1 | recepción RTU si `loop()` tarda más de un carácter | **corregido**, con regresión |
| E-1 | `SERIAL_8E1` truncado en ARM | **corregido** |
| B-1 | pasarela pierde ~1/1000 | **no reproducido**: 0 perdidas en 4781 |
| B-2 | reset con trama partida | **abierto**, sólo en `run_bench.sh` |
| B-3 | 78 ms por petición en la pasarela | medio: es el tiempo de espera de TCP y del enlace |
| H-1, H-2, H-3, H-4, H-5, H-6 | peticiones sobre las baterías | **hecho** |
| H-7 | `begin()` antes de WiFi en ESP32 | documentado; es de la plataforma |

El detalle de cada uno, con la medición que lo respalda, está en
`ModbusForAllMCUs-informe-sesion-2026-12-05.md`.
