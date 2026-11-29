# Modbus for All MCUs — architecture

Status: phases 1-3 implemented (core, services, RTU/TCP ports, gateway and
aggregator; 30 host tests).  Phase 4 (TLS) is pending.  Version 4.3.0 remains
the stable 4.x release.  The 5.0 line intentionally drops the 4.x class/template API; it is a
new library under the `modbus` namespace.

## Why

The 4.x code mixes four responsibilities in the same objects:

- `Modbus` owns the register table, the PDU codec and the client request
  builders;
- `ModbusAPI<T>` adds the public API through CRTP inheritance;
- `ModbusTCPTemplate<SERVER, CLIENT>` mixes frame parsing, connections,
  transactions and the template parameters;
- gateways and aggregators are built by hand with `onRaw` callbacks, as in
  `examples/Bridge/true`.

That is hard to audit and hard to compose.  A gateway should not need to know
how a TCP transaction table works, and an aggregator should not need to know
how RTU framing works.

## Modules

```
core/
  Types.h          Result, Area, Address, Function, limits
  Frame.h          unit, transaction id, peer, PDU buffer, size
  RegisterBank.h   fixed table, add/remove/read/write
  Pdu.h            pure functions: request -> response / response -> values

transport/
  Port.h           the only interface services depend on
  RtuPort.h        serial line, CRC, t3.5, server/client roles
  TcpPort.h        generic Server/Client pair; ESP and Ethernet aliases
  TlsPort.h        generic TLS Server/Client pair + ESP adapters

services/
  Server.h         Port + RegisterBank: request -> response
  Client.h         Port + operation queue: request -> response callback
  Gateway.h        Server-side Port <-> Client-side Port, raw forwarding
  Aggregator.h     Client(s) + Server: poll slaves into the local bank
  Router.h         optional: multiple upstreams by unit id
```

Dependency direction is one way:

```
examples/apps  ->  services  ->  core
                         ^
                         |
                    transport/Port.h
```

`core` must not include WiFi, Ethernet, TLS or Arduino beyond integer types and
`millis()` in the service layer.  `Port` is the seam: a fake port is enough to
test gateway and aggregator without hardware.

## Frame and Port

```cpp
struct Frame {
    uint8_t  unit = 0;           // RTU address or TCP unit id
    uint16_t transactionId = 0;  // TCP only
    uint32_t peer = 0;           // TCP only (IPv4)
    uint8_t  pdu[253];
    uint16_t size = 0;
    bool     broadcast = false;
    bool     response = false;   // set by the transport for client ports
};

class Port {
  public:
    virtual bool begin() = 0;
    virtual void task() = 0;
    virtual bool receive(Frame& out) = 0;  // non blocking
    virtual bool send(const Frame& in) = 0;
};
```

A transport is dumb: bytes in, `Frame` out, `Frame` in, bytes out.  It does not
parse function codes and does not own the register table.

## Services

### Server

```cpp
RegisterBank bank;
RtuPort serial(Serial1, /*dePin=*/-1);       // server role
Server server(serial, bank, /*unit=*/1);

void setup() {
    bank.add(coil(0), 0);
    bank.add(holding(0), 1234);
    serial.begin(9600);
}
void loop() { server.task(); }
```

`Server::task()` reads frames, filters the unit id (broadcast included),
validates the PDU, applies it to the bank and writes the response back through
the same port.  No inheritance, no template parameters.

### Client

```cpp
RtuPort serial(Serial1, /*dePin=*/-1);       // client role
Client client(serial);

void read() {
    client.readHolding(/*unit=*/1, /*address=*/0, /*count=*/2,
        [](void* ctx, Result result, const Frame& response) {
            // response.pdu holds the FC 03 response
        }, nullptr);
}
void loop() { client.task(); }
```

`Client` owns the pending-operation table and timeout policy.  The transport
only carries frames.

### Gateway (RTU <-> TCP)

```cpp
RtuPort rtu(Serial1, /*dePin=*/-1);          // RTU server side
TcpClientPort tcp;                           // upstream TCP client
Gateway gateway(rtu, tcp);

void setup() {
    tcp.connect(IPAddress(192,168,1,10), 502);
    gateway.addRoute(/*rtuUnit=*/1, /*tcpUnit=*/1);
    gateway.addRoute(/*rtuUnit=*/2, /*tcpUnit=*/2);
}
void loop() { gateway.task(); }
```

`Gateway` copies the raw PDU, maps the unit id, sends it through a `Client` on
the upstream port, and when the response arrives it writes it back through the
downstream `Port` with the original unit/transaction/peer.  A reverse gateway
is another instance with the ports swapped; both can run at the same time.

### Aggregator (many slaves -> one server)

```cpp
TcpServerPort tcpServer;                     // the map exposed to SCADA
RegisterBank bank;
Server local(tcpServer, bank);

RtuPort rtuBus(Serial1, /*dePin=*/-1);
Client slave1(rtuBus);

TcpClientPort tcpSlave;
Client slave2(tcpSlave);

Aggregator agg(local);
agg.readHolding(slave1, /*unit=*/1, /*from=*/0, /*to=*/10, /*count=*/10, 1000);
agg.readHolding(slave2, /*unit=*/7, /*from=*/100, /*to=*/20, /*count=*/10, 500);

void loop() {
    agg.task();   // polls slaves and writes into `bank`
}
```

The aggregator schedules reads, one outstanding read per slave, and writes the
result into the local server bank.  A failed read leaves the previous value and
marks the map with a quality/status register (optional, next phase).

## Composition rules

- A `Port` has no Modbus knowledge.  A `Server` has no transport knowledge.
  A `Client` has no transport knowledge.  A `Gateway` has no register table.
- One object, one responsibility.  No multiple inheritance.
- Fixed-size storage for the hot path; no `new` per frame.  Dynamic containers
  only where the platform has an allocator and the user accepts it.
- Callbacks are a small `Callback` struct `{ void* ctx; fn }`, not
  `std::function`, so AVR and 32-bit builds use the same API.
- Errors are `Result`; no exceptions, no hidden global state.
- Every service has a `task()` method and never blocks.

## Planned files and phases

### Phase 1 — core and host tests (no network) — done

- `core/Types.h`, `core/Frame.h`, `core/RegisterBank.h/.cpp`, `core/Pdu.h/.cpp`
- `transport/Port.h`
- `services/Server.h/.cpp`, `services/Client.h/.cpp`
- fake `Port` tests for FC 01/02/03/04/05/06/0F/10, timeouts, broadcast.
- Acceptance: `pio test -e native`; no Arduino/WiFi includes in `core`.

### Phase 2 — RTU and TCP transports — done

- `transport/RtuPort.h/.cpp` (CRC, t3.5, broadcast, one pending request).
- `transport/TcpPort.h` (generic `Server`/`Client`, ESP WiFi and AVR Ethernet
  aliases), non-blocking parser, transaction ids.
- Tests for partial frames, wrong protocol id, timeouts, disconnect.
- Acceptance: host fake socket tests + compile matrix.

### Phase 3 — gateway and aggregator — done

- `services/Gateway.h/.cpp`, `services/Aggregator.h/.cpp`.
- Examples: `examples/v5/GatewayRtuTcp`, `examples/v5/Aggregator`.
- Tests: two fake ports, route mapping, response path, poll scheduling.
- Acceptance: RTU<->TCP gateway and 2-slave aggregator demonstrated on ESP.

### Phase 4 — TLS and platform adapters — pending

- `transport/TlsPort.h` generic over TLS Server/Client.
- ESP8266 BearSSL adapter, ESP32 client adapter (server only with an external
  TLS server implementation), custom adapter header.
- Documentation and compile matrix.

## What happens to 4.3

- 4.3.0 stays tagged and released; it is the compatibility line.
- 5.0 lives on `modular/v5` and uses the `modbus` namespace, not `Modbus*`.
- No compatibility wrappers in 5.0.  Migration examples will be provided.
- A user with existing sketches keeps using 4.3; a new project uses 5.0.

## Acceptance criteria for “easy to audit”

- Each file fits on one screen where practical; no file over ~400 lines.
- `core` has no platform `#include`.
- A gateway can be understood by reading `Gateway.cpp` and `Port.h` only.
- A new transport implements four methods and is testable with a fake peer.
- Every service has a test that runs on the host with ASan/UBSan.
