# Coming from another Modbus library

This page is for people who already have a working sketch with `modbus-esp8266`,
`SimpleModbusSlave` or `SimpleModbusMaster` and want the same thing here.  Every row of the
"here" column comes from an example in this repository that compiles; the example is named
so you can read it whole.

The one change that matters: **in this library a register is a variable of your program.**
There is no call to read one and no call to write one.

## `modbus-esp8266`

| I want to | In `modbus-esp8266` | Here |
|---|---|---|
| declare registers | `mb.addHreg(0, 0, 10)` | `uint16_t r[10]; esclavo.holding(0, r, 10);` |
| read one of my registers | `v = mb.Hreg(3)` | `v = r[3]` |
| write one of my registers | `mb.Hreg(3, v)` | `r[3] = v` |
| serve the bus | `mb.task()` | `esclavo.task()` |
| read from a slave | `mb.readHreg(id, dir, buf, n, cb)` and wait for the callback | `maestro.readHolding(id, dir, n, buf, cadaMs)` once in `setup()` |
| write to a slave | `mb.writeHreg(id, dir, v, cb)` and wait | `valor = v; maestro.request(linea);` |
| know whether it failed | the code in the callback | `maestro.ok(linea)`, `maestro.fails(linea)` |
| know the master wrote | `onSetHreg(offset, cb)` and friends | `onWrite()` |

Examples: [SlaveReadWrite](../examples/SlaveReadWrite/), [MasterReadWrite](../examples/MasterReadWrite/).

## `SimpleModbusSlave`

| I want to | In `SimpleModbusSlave` | Here |
|---|---|---|
| declare registers | `unsigned int holdingRegs[TOTAL_REGS_SIZE];` | `uint16_t registros[N]; esclavo.holding(0, registros, N);` |
| read one of my registers | `holdingRegs[3]` | `registros[3]` |
| write one of my registers | `holdingRegs[3] = v;` | `registros[3] = v;` |
| serve the bus | `modbus_update(holdingRegs);` inside `loop()` | `esclavo.task();` inside `loop()` |
| coils or discrete inputs | **it does not have them**: it serves functions 3, 6 and 16 only | `uint16_t bobinas[N]; esclavo.coils(0, bobinas, N);` and `esclavo.discretes(...)` |
| know the master wrote | there is no callback; the library only copies into `holdingRegs[]` | `onWrite()` |

The big difference: `SimpleModbusSlave` works on one `holdingRegs[]` array that you pass to
`modbus_update()` on every pass, and it only answers read-holding, write-single and
write-multiple.  Here each area has its own array and you do not pass it to `task()`; the
servers hold the address since `addBlock()`.

Example: [SlaveReadWrite](../examples/SlaveReadWrite/).

## `SimpleModbusMaster`

| I want to | In `SimpleModbusMaster` | Here |
|---|---|---|
| declare the packets | an `SMM_Packet` per slave, filled by hand: `SMM_packet1->SMM_id = 2; SMM_packet1->SMM_function = SMM_READ_HOLDING_REGISTERS; ...` (`SimpleModbusMasterUap`, the fork the Spray Dryer project uses) | one call per line in `setup()`: `maestro.readHolding(id, dir, n, buf, cadaMs)` |
| run the traffic | `SMM_modbus_update(SMM_packets);` | `maestro.task();` |
| read the answer | the values land in `SMM_register_array` through the packet | the values land in the array you passed to `readHolding()` |
| know whether it worked | `SMM_packet->SMM_successful_requests` and `SMM_total_errors` | `maestro.ok(linea)` and `maestro.fails(linea)` |
| write to a slave | a packet with `SMM_function` 6 or 16 | `maestro.writeHolding(id, dir, n, valores, cadaMs)` |
| ask now instead of on the period | there is no separate trigger: the scan goes through every packet, so you change the packet and wait for the next pass | `maestro.request(linea)` |

Example: [MasterReadWrite](../examples/MasterReadWrite/).

## Which example to start with

| You need | Read |
|---|---|
| a slave on RS-485, the short way | [SlaveReadWrite](../examples/SlaveReadWrite/) |
| the same slave with the main library | [SlaveReadWriteCore](../examples/SlaveReadWriteCore/) |
| a master that polls and writes | [MasterReadWrite](../examples/MasterReadWrite/) |
| a slave over WiFi | [TcpSlaveReadWrite](../examples/TcpSlaveReadWrite/) |
| two slaves published to a SCADA | [RtuToTcpBridge](../examples/RtuToTcpBridge/) |
