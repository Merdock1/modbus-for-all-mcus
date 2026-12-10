# Vengo de otra librería

Esta página es para quien ya tiene un sketch funcionando con `modbus-esp8266`,
`SimpleModbusSlave` o `SimpleModbusMaster` y quiere lo mismo acá.  Cada fila de la columna
"acá" sale de un ejemplo de este repositorio que compila; el ejemplo está nombrado para que
lo puedas leer entero.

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
| saber si falló | el código del callback | `maestro.ok(linea)`, `maestro.fails(linea)` |
| saber que el maestro escribió | comparar con el valor anterior | `onWrite()` |

Ejemplos: [SlaveReadWrite](../examples/SlaveReadWrite/), [MasterReadWrite](../examples/MasterReadWrite/).

## `SimpleModbusSlave`

| Quiero | En `SimpleModbusSlave` | Acá |
|---|---|---|
| declarar registros | `unsigned int holdingRegs[TOTAL_REGS_SIZE];` | `uint16_t registros[N]; esclavo.holding(0, registros, N);` |
| leer un registro mío | `holdingRegs[3]` | `registros[3]` |
| escribir un registro mío | `holdingRegs[3] = v;` | `registros[3] = v;` |
| atender el bus | `modbus_update();` dentro de `loop()` | `esclavo.task();` dentro de `loop()` |
| declarar bobinas y entradas discretas | viven dentro del mismo `regs[]` en posiciones fijas | `uint16_t bobinas[N]; esclavo.coils(0, bobinas, N);` y `esclavo.discretes(...)` |
| saber que el maestro escribió | comparar con el valor anterior | `onWrite()` |

La diferencia grande: `SimpleModbusSlave` mete todo en un solo arreglo `regs[]` y vos indexás
con desplazamientos; acá cada área es su propio arreglo y la dirección es el índice en ese
arreglo.

Ejemplo: [SlaveReadWrite](../examples/SlaveReadWrite/).

## `SimpleModbusMaster`

| Quiero | En `SimpleModbusMaster` | Acá |
|---|---|---|
| declarar los paquetes | una estructura `Packet` por esclavo, llena a mano, y después `modbus_configure(..., packets, ...)` | una llamada por línea en `setup()`: `maestro.readHolding(id, dir, n, buf, cadaMs)` |
| mover el tráfico | `modbus_update();` | `maestro.task();` |
| leer la respuesta | los valores caen en tu arreglo de registros a través del paquete | los valores caen en el arreglo que le pasaste a `readHolding()` |
| saber si anduvo | `packet.successful_requests` / `packet.failed_requests` | `maestro.ok(linea)` y `maestro.fails(linea)` |
| escribir en un esclavo | un paquete con función 6 o 16 | `maestro.writeHolding(id, dir, n, valores, cadaMs)` |
| preguntar ya, sin esperar el período | cambiar el tipo del paquete a `PACKET_TYPE_SLAVE` y llamar a `modbus_update()` | `maestro.request(linea)` |

Ejemplo: [MasterReadWrite](../examples/MasterReadWrite/).

## Con cuál ejemplo empezar

| Necesitás | Leé |
|---|---|
| un esclavo por RS-485, por el camino corto | [SlaveReadWrite](../examples/SlaveReadWrite/) |
| el mismo esclavo con la librería principal | [SlaveReadWriteCore](../examples/SlaveReadWriteCore/) |
| un maestro que sondea y escribe | [MasterReadWrite](../examples/MasterReadWrite/) |
| un esclavo por WiFi | [TcpSlaveReadWrite](../examples/TcpSlaveReadWrite/) |
| dos esclavos publicados a un SCADA | [RtuToTcpBridge](../examples/RtuToTcpBridge/) |
