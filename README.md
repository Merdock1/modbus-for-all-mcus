# Modbus for All MCUs

Composition-based Modbus library for Arduino-class MCUs: **RTU**, **ASCII**, **TCP** and
(later) **Modbus/TCP Security**, with **server**, **client**, **gateway** and
**aggregator** built from small modules.

> Status: **5.0.0-beta.2**. Core, services, RTU and TCP transports are
> implemented; **155 host tests** (152 distinct) cover RTU/ASCII/TCP byte-level transports,
> server, client, gateway, aggregator, application write policy, authorization
> and the function-code set.  The base RTU server/client now fits an Arduino
> Nano: 668 B server, 983 B client (see [docs/AVR.md](docs/AVR.md)).
> TLS client and ESP8266 BearSSL server are experimental; role authorization
> and OpenSSL peer testing are still pending. The stable 4.x line
> remains at [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266)
> (tags `v4.2.0`, `v4.3.0`); the 5.0 API is intentionally not compatible.

## Architecture

```
core/        Frame, RegisterBank, Pdu, Result, Address   (no network, host-testable)
transport/   Port interface + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

A `Port` moves complete frames and nothing else. A `Server` applies frames to a
`RegisterBank`. A `Client` matches responses and owns timeouts. A `Gateway`
forwards raw PDUs between two ports. An `Aggregator` polls slaves into a local
server map. No CRTP, no inheritance hierarchy, no `onRaw` spaghetti.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
The complete public API is in [docs/API.md](docs/API.md).  Coming from
`modbus-esp8266`, `SimpleModbusSlave` or `SimpleModbusMaster`?  [docs/MIGRATION.md](docs/MIGRATION.md) has the translation table.

## Implemented API

### RTU server

```cpp
#include <ModbusForAllMCUs.h>
#include <modbus/RtuPort.h>

uint16_t holding[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::RtuPort port(Serial, /*dePin=*/-1);
modbus::Server server(port, bank, /*unit=*/1);

void setup() {
    Serial.begin(9600, SERIAL_8E1);  // Modbus RTU default: 8E1
    bank.addBlock(modbus::Area::Holding, 0, holding, 32);
    server.begin();  // validates the unit and starts the port
}
void loop() { server.task(); }
```

Optional master-write notification: `server.onWrite(callback)` runs once after
an accepted write (FC05/06/0F/10/16/17) and can save a setpoint or trigger an
action without polling.  It costs 4 B RAM / ~230 B flash on Uno and can be
compiled out with `-DMODBUS_ENABLE_ON_WRITE=0`.

### Client

```cpp
#include <ModbusForAllMCUs.h>

modbus::RtuPort port(Serial1, /*dePin=*/-1);
modbus::Client client(port);            // millis() + 1000 ms
uint16_t value;
bool lastOk = false;

void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);
}

void setup() {
    Serial1.begin(9600, SERIAL_8E1);
    client.begin();
}
void loop() {
    client.task();                      // no waiting: sends one frame per call
    static uint32_t lastPoll = 0;
    if (millis() - lastPoll >= 500) {
        lastPoll = millis();
        if (!client.readHolding(1, 0, 1, &value, &onRead)) lastOk = false;
    }
}
```

### Easy layer (serial only)

```cpp
#include <ModbusEasy.h>

enum : uint16_t { ANALOG_IN, SETPOINT, TOTAL };
uint16_t reg[TOTAL];
ModbusRtuSlave slave(Serial, 1);

void setup() { slave.holding(0, reg, TOTAL); slave.begin(9600); }
void loop()  { slave.task(); reg[ANALOG_IN] = analogRead(A0); }
```

`ModbusRtuMaster` does the same for a master: describe the polling table once
and call `task()` in `loop()`.  See [docs/API.md](docs/API.md#easy-layer) and the serial pins of every
board in [docs/PINS.md](docs/PINS.md); the bench used for the hardware
measurements, with its wiring and its traps, is [docs/BENCH.md](docs/BENCH.md).

### Gateway RTU <-> TCP

```cpp
modbus::RtuPort rtu(Serial1, -1);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis);

void setup() {
    gateway.begin();
    tcp.connect(IPAddress(192, 168, 1, 10), 502);
    gateway.addRoute(/*RTU unit=*/1, /*TCP unit=*/1);
}
void loop() { gateway.task(); }
```

### Aggregator (many slaves -> one TCP map)

```cpp
modbus::TcpServer tcpServer(502);
uint16_t localMap[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(Serial1, -1);
modbus::Client slave(rtu, millis);
modbus::Aggregator agg(local, millis);

void setup() {
    bank.addBlock(modbus::Area::Holding, 10, localMap, 2);
    agg.addHolding(slave, /*unit=*/1, /*from=*/0, /*to=*/10, /*count=*/2, 1000);
    agg.begin();
}
void loop() { agg.task(); }
```

## Tests and examples

```bash
pio test -e native
pio test -e native-transport
./scripts/build_examples.sh
```

Host tests cover the base function-code set, client/server errors, CRC/framing
statistics, TCP partial-frame timeouts, RTU/TCP byte-level paths, gateway queues
exceptions and multi-slave aggregation with ASan/UBSan.  Optional FC14/15,
device identification and diagnostics are enabled on non-AVR targets.

## Examples

The repository includes `EasyRtuSlave`/`EasyRtuMaster` for the easy layer, plus
RTU/ASCII client/server, TCP client/server and four gateway
combinations. See [examples/README.md](examples/README.md) for the board matrix,
wiring and routing rules.

## Platform notes

- `RtuPort` uses `Stream`, so it works with `HardwareSerial`, `SoftwareSerial`
  or any Arduino stream.
- `TcpPort` is header-only and templated over a `Server`/`Client` pair. On
  ESP8266/ESP32 the aliases `TcpServer` and `TcpClient` are provided.
- For AVR + W5x00, include `Ethernet.h` and instantiate
  `TcpServerPort<EthernetServer, EthernetClient>` /
  `TcpClientPort<EthernetClient>`.
- TLS: an experimental `Port` adapter, not a change to the core.

## Compatibility line

4.3 remains the stable release for existing projects. Do not mix `lib_deps`
between the two names: headers (`<modbus/...>` vs `<ModbusRTU.h>`) and APIs are
different.

## License

BSD 3-Clause, see [LICENSE.txt](LICENSE.txt).  The 5.0 line is a new code base;
the projects it grew from and the ideas it borrows are credited in
[ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md).

## Working rules

What stays out of git, the board-identity policy and how to check before
pushing are in [CONTRIBUTING.md](CONTRIBUTING.md).
