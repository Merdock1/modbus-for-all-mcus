# Vengo de otra librería

Esta página es para quien ya tiene un sketch funcionando con `modbus-esp8266`,
`SimpleModbusSlave` o `SimpleModbusMaster` y quiere lo mismo acá.  Cada fila de la columna
"acá" sale de un ejemplo de este repositorio que compila; el ejemplo está nombrado para que lo
puedas leer entero.

El único cambio que importa: **en esta librería un registro es una variable de tu programa.**
No hay ninguna llamada para leerlo ni para escribirlo.

## `modbus-esp8266`

| Quiero | En `modbus-esp8266` | Acá |
|---|---|---|
| declarar registros | `mb.addHreg(0, 0, 10)` | `uint16_t r[10]; esclavo.holding(0, r, 10);` |
| leer un registro mío | `v = mb.Hreg(3)` | `v = r[3]` |
| escribir un registro mío | `mb.Hreg(3, v)` | `r[3] = v` |
| atender el bus | `mb.task()` | `esclavo.task()` |
| leer de un esclavo | `mb.readHreg(id, dir, buf, n, cb)` y esperar el callback | `maestro.readHolding(id, dir, n, buf, cadaMs)` una vez en `setup()` |
| escribir en un esclavo | `mb.writeHreg(id, dir, v, cb)` y esperar | `valor = v; maestro.request(linea);` |
| saber si falló | el código que devuelve el callback | `maestro.ok(linea)`, `maestro.fails(linea)` |
| saber que el maestro escribió | `mb.onSetHreg(offset, cb)` y sus parientes | `onWrite()` |

Ejemplos: [EsclavoLeerEscribir](../../examples/es/EsclavoLeerEscribir/),
[MaestroLeerEscribir](../../examples/es/MaestroLeerEscribir/).

## `SimpleModbusSlave`

| Quiero | En `SimpleModbusSlave` | Acá |
|---|---|---|
| declarar registros | `unsigned int holdingRegs[TOTAL_REGS_SIZE];` y pasarlo en cada vuelta | `uint16_t registros[N]; esclavo.holding(0, registros, N);` |
| leer un registro mío | `holdingRegs[3]` | `registros[3]` |
| escribir un registro mío | `holdingRegs[3] = v;` | `registros[3] = v;` |
| atender el bus | `modbus_update(holdingRegs);` dentro de `loop()` | `esclavo.task();` dentro de `loop()` |
| bobinas o entradas discretas | **no tiene**: atiende las funciones 3, 6 y 16 solamente | `uint16_t bobinas[N]; esclavo.coils(0, bobinas, N);` y `esclavo.discretes(...)` |
| saber que el maestro escribió | no hay callback; la librería sólo copia en `holdingRegs[]` | `onWrite()` |

La diferencia grande: `SimpleModbusSlave` trabaja sobre un único arreglo `holdingRegs[]` que le
pasás a `modbus_update()` en cada vuelta, y sólo responde lectura de holding, escritura de uno y
escritura de varios.  Acá cada área tiene su propio arreglo y no se lo pasás a `task()`; los
servidores guardan la dirección desde `addBlock()`.

Ejemplo: [EsclavoLeerEscribir](../../examples/es/EsclavoLeerEscribir/).

## `SimpleModbusMaster`

| Quiero | En `SimpleModbusMaster` | Acá |
|---|---|---|
| declarar los paquetes | un `SMM_Packet` por esclavo, lleno a mano: `SMM_packet1->SMM_id = 2; SMM_packet1->SMM_function = SMM_READ_HOLDING_REGISTERS; ...` (`SimpleModbusMasterUap`, el fork que usa el proyecto del Spray Dryer) | una llamada por línea en `setup()`: `maestro.readHolding(id, dir, n, buf, cadaMs)` |
| mover el tráfico | `SMM_modbus_update(SMM_packets);` | `maestro.task();` |
| leer la respuesta | los valores caen en `SMM_register_array` a través del paquete | los valores caen en el arreglo que le pasaste a `readHolding()` |
| saber si anduvo | `SMM_packet->SMM_successful_requests` y `SMM_total_errors` | `maestro.ok(linea)` y `maestro.fails(linea)` |
| escribir en un esclavo | un paquete con `SMM_function` 6 o 16 | `maestro.writeHolding(id, dir, n, valores, cadaMs)` |
| preguntar ya, sin esperar el período | no hay un disparador aparte: el barrido recorre todos los paquetes, así que cambiás el paquete y esperás la próxima vuelta | `maestro.request(linea)` |

Ejemplo: [MaestroLeerEscribir](../../examples/es/MaestroLeerEscribir/).

## Con cuál ejemplo empezar

| Necesitás | Leé |
|---|---|
| un esclavo por RS-485, por el camino corto | [EsclavoLeerEscribir](../../examples/es/EsclavoLeerEscribir/) |
| el mismo esclavo con la librería principal | [EsclavoLeerEscribirNucleo](../../examples/es/EsclavoLeerEscribirNucleo/) |
| un maestro que sondea y escribe | [MaestroLeerEscribir](../../examples/es/MaestroLeerEscribir/) |
| un esclavo por WiFi | [EsclavoLeerEscribirTcp](../../examples/es/EsclavoLeerEscribirTcp/) |
| dos esclavos publicados a un SCADA | [PuenteRtuATcp](../../examples/es/PuenteRtuATcp/) |
