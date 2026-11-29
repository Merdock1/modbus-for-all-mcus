# Modbus for All MCUs

Composition-based Modbus library for Arduino-class MCUs: **RTU**, **TCP** and
(later) **Modbus/TCP Security**, with **server**, **client**, **gateway** and
**aggregator** built from small modules.

> Status: **5.0.0-alpha.1**. Core, services, RTU and TCP transports are
> implemented; **30 host tests** cover RTU/TCP byte-level transports, server, client, gateway, aggregator and the full function-code set.
> A real TLS `Port` is the next phase. The stable 4.x line
> remains at [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266)
> (tags `v4.2.0`, `v4.3.0`); the 5.0 API is intentionally not compatible.

## Architecture

```
core/        Frame, RegisterBank, Pdu, Result, Address   (no network, host-testable)
transport/   Port interface + RtuPort, TcpPort
services/    Server, Client, Gateway, Aggregator
```

A `Port` moves complete frames and nothing else. A `Server` applies frames to a
`RegisterBank`. A `Client` matches responses and owns timeouts. A `Gateway`
forwards raw PDUs between two ports. An `Aggregator` polls slaves into a local
server map. No CRTP, no inheritance hierarchy, no `onRaw` spaghetti.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Implemented API

### RTU server

```cpp
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

modbus::RegisterBank bank;
modbus::RtuPort port(Serial, /*dePin=*/-1);
modbus::Server server(port, bank, /*unit=*/1);

void setup() {
    bank.add(modbus::holding(0), 1234);
    port.begin();
}
void loop() { server.task(); }
```

### Client

```cpp
modbus::RtuPort port(Serial1, -1);
modbus::Client client(port, millis, 1000);
uint16_t value;

void loop() {
    if (!client.readHolding(1, 0, 1, &value, nullptr, nullptr)) {
        // transport busy or invalid arguments
    }
    client.task();
}
```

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
modbus::RegisterBank bank;
modbus::Server local(tcpServer, bank, 0);

modbus::RtuPort rtu(Serial1, -1);
modbus::Client slave(rtu, millis);
modbus::Aggregator agg(local, millis);

void setup() {
    agg.addHolding(slave, /*unit=*/1, /*from=*/0, /*to=*/10, /*count=*/2, 1000);
    agg.begin();
}
void loop() { agg.task(); }
```

## Tests and examples

```bash
pio test -e native
pio test -e native-transport
pio ci --board=uno --lib=. examples/RtuServer/RtuServer.ino
pio ci --board=esp32doit-devkit-v1 --lib=. examples/GatewayRtuTcp/GatewayRtuTcp.ino
pio ci --board=esp32doit-devkit-v1 --lib=. examples/Aggregator/Aggregator.ino
```

Host tests use fake ports and cover FC 01/02/03/04/05/06/0F/10, client
timeouts, unit mapping, gateway forwarding and multi-slave aggregation with
ASan/UBSan.

## Platform notes

- `RtuPort` uses `Stream`, so it works with `HardwareSerial`, `SoftwareSerial`
  or any Arduino stream.
- `TcpPort` is header-only and templated over a `Server`/`Client` pair. On
  ESP8266/ESP32 the aliases `TcpServer` and `TcpClient` are provided.
- For AVR + W5x00, include `Ethernet.h` and instantiate
  `TcpServerPort<EthernetServer, EthernetClient>` /
  `TcpClientPort<EthernetClient>`.
- TLS: planned as another `Port` adapter, not a change to the core.

## Compatibility line

4.3 remains the stable release for existing projects. Do not mix `lib_deps`
between the two names: headers (`<modbus/...>` vs `<ModbusRTU.h>`) and APIs are
different.

## License

BSD 3-Clause. Original credits: Andre Sarmento Barbosa and Alexander Emelianov.
