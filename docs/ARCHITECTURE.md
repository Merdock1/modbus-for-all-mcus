# Architecture

```
core/        Frame, RegisterBank, Pdu, Result/Exception, Address, ServerState
transport/   Port + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

## Principles

- `core/` has no Arduino/network dependency and is host-testable.
- `Port` is the only seam: `begin`, `task`, `receive(Frame&)`, `send`, plus
  `connected`, `isSerialLine`, `isAsciiLine`, `stats`, `setAsciiDelimiter`.
- A `Port` moves complete frames; it never parses a function code.
- `Server` applies a PDU to a `RegisterBank` and optional `DeviceHooks`.
- `Client` correlates responses, owns timeouts and validates echoes.
- `Gateway` forwards PDUs between two ports and keeps a TCP→serial FIFO.
- `Aggregator` polls slaves and writes their holding registers into a local
  server bank.
- No CRTP, no multiple inheritance, no dynamic allocation in the core data path.

## Server

```cpp
uint16_t holding[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::RtuPort port(Serial, /*dePin=*/-1);
modbus::Server server(port, bank, /*unit=*/1);

void setup() {
    bank.addBlock(modbus::Area::Holding, 0, holding, 32);
    server.begin();
}
void loop() { server.task(); }
```

`Server` keeps one request frame, a `ServerState` (listen-only, counters, event
log, ASCII delimiter) and statistics. Optional policy:

```cpp
server.onAuthorize(policy, ctx);   // deny -> exception 01
server.onError(errorCallback, ctx); // RequestInfo (unit, FC, address)
```

## Client

```cpp
modbus::RtuPort port(Serial1, -1);
modbus::Client client(port, millis, 1000);
uint16_t value;
void loop() {
    client.readHolding(1, 0, 1, &value);
    client.task();
}
```

The client owns one request and one response frame as members. High-level
methods cover FC01–FC06, FC0F/10, FC14/15 (multi-record), FC16/17, FC07/08,
FC0B/0C, FC11, FC18 and FC2B/0E (including automatic pagination). `requestRaw`
covers custom PDUs. `lastError()` is local status; `lastExceptionCode()` is the
wire exception.

## Gateway and Aggregator

```cpp
modbus::RtuPort rtu(Serial1, -1);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis);
gateway.addRoute(/*downstream*/ 1, /*upstream*/ 7);
```

```cpp
modbus::TcpServer localPort(502);
uint16_t map[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::Server local(localPort, bank, 0);
modbus::Aggregator agg(local, millis);
bank.addBlock(modbus::Area::Holding, 10, map, 2);
agg.addHolding(client, 1, /*from*/ 0, /*to*/ 10, /*count*/ 2, 1000);
```

## Errors

`Result` is the local status space (`0x20–0x28` for server-generated errors);
`Exception` holds the Modbus wire codes (01, 02, 03, 04, 05, 06, 08, 0A, 0B).
The PDU maps local status to the wire exception. `Result::ExceptionReceived`
means the remote answered with an exception; use `Client::lastExceptionCode()`.

## Platform budget

- ATmega328P: 32 registers, 4 pending, FC14/15 disabled. See `docs/AVR.md`.
- RTU/ASCII fit in 2 KB RAM; TCP/TLS are not AVR targets.
- `scripts/avr_budget.sh` enforces static RAM and stack in CI.
- TLS is experimental: client on ESP32/ESP8266, server on ESP8266 BearSSL.
  ESP32 server, role extraction and OpenSSL handshake tests are pending.

## Repository layout

```
src/modbus/           library
examples/             one sketch per role/combination
test/test_core/       services + PDU host tests
test/test_rtu|ascii|tcp|tls/  transport host tests
test/test_interop/    POSIX server + external Python client
audits/               owner audit reports and probes
docs/modbus/          official Modbus PDFs + EULA
```
