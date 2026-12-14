# Examples

Every example has a `USER SETTINGS` block at the top: serial pins, baud rate,
unit id, Wi-Fi credentials and upstream IP. Change those values only.

First time?  Start with [../docs/GETTING_STARTED.md](../docs/GETTING_STARTED.md): it builds
`FirstRtuSlave`, `FirstRtuMaster`, `FirstTcpSlave` and `FirstTcpMaster` step by step.

Coming from another library?  [../docs/MIGRATION.md](../docs/MIGRATION.md) has the
side-by-side table, and each row names the example it comes from.

## Platform matrix

| Example | AVR | ESP32 | STM32 | Notes |
|---|---|---|---|---|
| `FirstRtuSlave` | yes | yes | yes | the guide's RTU slave: four registers, four coils |
| `FirstRtuMaster` | yes | yes | yes | the guide's RTU master: reads and writes them |
| `FirstRtuSlaveSoftSerial` | yes | no | no | the same slave on a Uno/Nano with the bus on SoftwareSerial, USB free (8N1) |
| `FirstRtuMasterSoftSerial` | yes | no | no | the same master on a Uno/Nano with the bus on SoftwareSerial, USB free (8N1) |
| `FirstTcpSlave` | no | yes | no | the same slave over WiFi (ESP32, ESP8266) |
| `FirstTcpMaster` | no | yes | no | the same master over WiFi (ESP32, ESP8266) |
| `RtuServer` | yes | yes | yes | one UART; Nano RAM documented in `docs/AVR.md` |
| `RtuServerOnWrite` | yes | yes | yes | one UART; notification after a master write |
| `EasyRtuSlave` | yes | yes | yes | easy layer: slave in one object |
| `EasyRtuMaster` | yes | yes | yes | easy layer: polls `EasyRtuSlave` and sends it a confirmed command, with retries; the two run together as they come |
| `RtuClient` | yes | yes | yes | one UART |
| `AsciiServer` | yes | yes | yes | one UART, 7E1 (Modbus ASCII) |
| `AsciiClient` | yes | yes | yes | one UART |
| `TcpServer` | no | yes | no | ESP8266/ESP32 Wi-Fi |
| `TcpClient` | no | yes | no | ESP8266/ESP32 Wi-Fi |
| `TlsClient` | no | yes | no | ESP32/ESP8266 TLS client |
| `TlsServer` | no | ESP8266 only | no | BearSSL mTLS server |
| `GatewayRtuToTcp` | no | yes | no | RTU server + TCP client |
| `GatewayTcpToRtu` | no | yes | no | TCP server + RTU client |
| `GatewayTcpToTcp` | no | yes | no | two TCP ports |
| `GatewayRtuToRtu` | no | yes | needs 2 UARTs | ESP32 Serial1/Serial2 |
| `Aggregator` | no | yes | no | TCP server fed by RTU slaves |
| `SlaveReadWrite` | yes | yes | yes | the five cases of a slave, easy layer |
| `SlaveReadWriteCore` | yes | yes | yes | the same, main library |
| `MasterReadWrite` | yes | yes | yes | polling and writing two slaves |
| `MasterReadWriteCore` | yes | yes | yes | the same with PollTable |
| `TcpSlaveReadWrite` | no | yes | no | the slave over Wi-Fi |
| `RtuToTcpBridge` | no | yes | no | RTU reads published to a SCADA |
| `ServerAllFunctions` | yes | yes | yes | one slave that answers the whole function table; on 2 KB boards the optional codes answer exception 01 |
| `ClientAllFunctions` | yes | yes | yes | one master that sends every function code once, against `ServerAllFunctions`; the result on the console or on the LED |

TCP examples need WiFi: ESP8266 or ESP32.  Wired Ethernet (W5100/W5500) is not
supported in this release (planned for 5.1); on AVR/STM32 keep the RTU examples. TLS is experimental and requires a 32-bit target.

## RTU wiring

- AVR: `Serial` on pins 0 (RX) / 1 (TX), or a `SoftwareSerial`/`AltSoftSerial`.
- ESP32: `Serial1` on GPIO18 (RX) / GPIO17 (TX).  Both are `#ifndef`, so they can be changed in the sketch or from the build (`-DMB_RX=4 -DMB_TX=5`).  Boards with PSRAM (ESP32-CAM, WROVER) use GPIO16/17 for it: pick free pins there.  An ESP32 needs the pins in `begin()`; without them `Serial1` is not routed to any pin.
- STM32: `Serial1`; use the board's default UART pins.
- **Auto-direction module** (only TX/RX/VCC/GND): leave `MB_DE_PIN = -1`.
- **MAX485**: connect DE and /RE together to a GPIO and set `MB_DE_PIN` to that
  pin; `RtuPort(stream, pin, true, baud)` drives it active-high.

The examples use one client and one server per bus. Use two instances if you
need both roles on a device.  Client examples poll with `millis()` and never
call `delay()` in `loop()`; `client.task()` must run on every pass.

## Two boards, one bus

`EasyRtuSlave` and `EasyRtuMaster` run against each other as they come, with no setting
changed:

```
board A: EasyRtuSlave,  unit 1: HR0 analog input, HR1 seconds, HR2 setpoint, COIL0 = LED
board B: EasyRtuMaster, reads HR0..HR2 of unit 1 every 200 ms and orders COIL0 on when
         HR0 > 512; the order counts as delivered only when the slave confirms it, and is
         retried up to 3 times if not
both 9600 8E1; ESP32 on GPIO18 (RX) / GPIO17 (TX)
A/B and GND connected between both RS-485 modules; 120 ohm at both ends.
```

## Named registers

Server examples name the registers with an `enum` per area and bind C++
references (`uint16_t& seconds = values[HR::Seconds];`) or a `modbus::Coil`, so
`loop()` reads like the application instead of using bare addresses.

## Gateway routing

`Gateway::addRoute(downstreamUnit, upstreamUnit)` maps the unit id seen by the
master to the unit id sent upstream:

```
RTU master -> [unit 1] gateway [unit 7] -> TCP server
gateway.addRoute(1, 7);
```

`Gateway` preserves the transaction id/peer for TCP and the unit id for RTU.
A missing route is silent on a serial downstream (so real slaves are not
disturbed) and answers exception 0A on TCP; an upstream timeout answers 0B.

## Build

```bash
pio ci --board=uno --lib=. examples/RtuServer/RtuServer.ino
pio ci --board=bluepill_f103c8 --lib=. examples/RtuServer/RtuServer.ino
pio ci --board=esp32doit-devkit-v1 --lib=. examples/GatewayRtuToTcp/GatewayRtuToTcp.ino
```

The CI builds the full matrix.
