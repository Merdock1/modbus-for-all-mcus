# All-ModBus-For-All-MCU

Modular Modbus library for Arduino-class MCUs: **RTU**, **TCP** and
**Modbus/TCP Security**, with server, client, gateway and aggregator built by
composition.

> Status: **5.0.0-alpha.1 / design**. The stable 4.x line remains at
> [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266)
> (tags `v4.2.0`, `v4.3.0`). The 5.0 API is new and intentionally not
> compatible with 4.x.

## Why a new name

The 4.x library is ESP8266-centric and mixes protocol, register storage and
transport in the same objects. This project starts from a clean core:

```
core/        Frame, RegisterBank, Pdu, Result
transport/   Port interface + RTU, TCP and TLS adapters
services/    Server, Client, Gateway, Aggregator
```

A `Port` moves frames; a `Server` applies frames to a `RegisterBank`; a `Client`
matches responses; a `Gateway` forwards frames between two ports; an
`Aggregator` polls slaves into one server map. No inheritance hierarchy, no
CRTP, no callback spaghetti.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the module contract and
phases.

## Planned API (not implemented yet)

```cpp
using namespace modbus;

RtuPort rtu(Serial1, /*dePin=*/-1);
RegisterBank bank;
Server server(rtu, bank, /*unit=*/1);

void setup() {
  bank.add(holding(0), 1234);
  rtu.begin(9600);
}
void loop() { server.task(); }
```

Gateway and aggregator examples are in the architecture document.

## Compatibility line

The 4.x line is not deprecated; it is the stable release for existing projects.
This repository will not publish 4.x tags. Do not mix `lib_deps` between the two
names: the headers (`<modbus/...>` vs `<ModbusRTU.h>`) and the API are different.

## License

BSD 3-Clause. Original credits: Andre Sarmento Barbosa and Alexander Emelianov.
