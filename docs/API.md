# API reference — 5.0.0-beta.2

All public types live in `namespace modbus`.  Include `modbus/Modbus.h` for the
core/services and the transport header you use (`modbus/RtuPort.h`,
`modbus/AsciiPort.h`, `modbus/TcpPort.h`, `modbus/TlsPort.h`).  The root
`ModbusForAllMCUs.h` includes the core and services.

## RegisterBank

```cpp
enum class BlockAccess : uint8_t { ReadWrite, ReadOnly };

class RegisterBank {
  struct Block { Area area; uint16_t start; uint16_t* values;
                 uint16_t count; BlockAccess access; };

  RegisterBank(Block* blocks = nullptr, uint8_t capacity = 0);

  bool addBlock(Area, uint16_t start, uint16_t* values, uint16_t count);
  bool addBlock(Area, uint16_t start, uint16_t* values, uint16_t count,
                BlockAccess access);
  bool removeBlock(Area, uint16_t start);
  bool setBlockAccess(Area, uint16_t start, BlockAccess);

  Result checkWrite(Address, uint16_t value) const;
  bool update(Address, uint16_t value);
  bool update(Address, const uint16_t* values, uint16_t count);
  bool write(Address, uint16_t value);
  bool write(Address, const uint16_t* values, uint16_t count);
  bool read(Address, uint16_t& value) const;
  bool read(Address, uint16_t* values, uint16_t count) const;
  bool contains(Address) const;
  uint32_t count() const;
  uint8_t blockCount() const;
  void clear();

  void setReadOnly(bool);
  bool isReadOnly() const;
  typedef Result (*WriteValidator)(void*, Area, uint16_t address, uint16_t value);
  void setWriteValidator(WriteValidator, void* context = nullptr);
};
```

- Blocks are contiguous ranges owned by the application; `addBlock` rejects
  overlap, zero length and ranges beyond address 0xFFFF.
- `addBlock` without `BlockAccess` is read/write.
- `checkWrite` returns `IllegalAddress` for an unmapped address,
  `IllegalValue` for a read-only/locked block, or the validator's result.
- `write` returns `false` for unmapped/read-only/locked addresses; it does not
  run the validator (the PDU layer does).
- `update` is the owner-side update path: it validates the mapped range but
  ignores read-only blocks, the global lock and the remote validator.  It lets
  `Aggregator` refresh a published read-only map; remote writes still use
  `write`/the PDU policy.
- Multi-register `read`/`write`/`update` reject a range that crosses 0xFFFF;
  `count()` is `uint32_t` so banks above 65535 words report correctly.
- `StaticBank<N, B=16>` stores `N` values and up to `B` blocks:

```cpp
modbus::StaticBank<32, 4> bank;
bank.add(modbus::holding(0), 0, 32);
bank.add(modbus::holding(100), 0, 4, modbus::BlockAccess::ReadOnly);
```

## Server

```cpp
struct RequestInfo { uint8_t unit, function; uint16_t address; };
struct ServerStats { uint32_t requests, responses, exceptions, ignored; };

Server(Port&, RegisterBank&, uint8_t unit = 1, DeviceHooks* = nullptr);
bool begin();
bool begin(uint32_t baud, uint8_t config);  // configures a HardwareSerial port
void task();
void setUnit(uint8_t);
void setHooks(DeviceHooks*);

void onError(ErrorCallback, void* context = nullptr);
void onAuthorize(AuthorizeCallback, void* context = nullptr);
void onAuthorizePeer(AuthorizePeerCallback, void* context = nullptr);
void onAuthorizeRequest(AuthorizeRequestCallback, void* context = nullptr);

const ServerStats& stats() const;
const ServerState& state() const;
const PortStats& portStats() const;
RegisterBank& bank();
```

`begin()` rejects unit 0 (and units >247) on a serial line.  A server is
**blocked until a begin succeeds**: `task()` before `begin()` does nothing, and
a rejected begin keeps it blocked.  `begin(baud, config)` is available when the port owns a
`HardwareSerial`; on ESP32 pass the pins to `Serial1.begin()` yourself and call
`server.begin()`.

Authorization runs before `Pdu::process`; denial answers exception 01 (and is
silent for broadcast).  `onAuthorizePeer` receives `PeerInfo`; the newer
`onAuthorizeRequest` receives the full range:

```cpp
struct AuthRequest {
    uint8_t function;
    bool isWrite;
    bool hasAddress;
    uint16_t readAddress, readCount;
    uint16_t writeAddress, writeCount;
};
```

For FC17 the legacy hooks are called twice (read range and write range) and both
must authorize.  Functions without a register address have `hasAddress=false`
and receive address 0 in the legacy hook.  `onAuthorizeRequest` takes
precedence when installed.

```cpp
struct PeerInfo {
    char address[16];  // dotted IPv4, empty if unknown
    uint16_t port;
    uint8_t connection; // transport slot
    bool secure;        // TLS
    uint8_t role;       // application-defined
};
```

Serial ports leave `PeerInfo` zeroed and return `false` from `Port::peerInfo`.
TCP/TLS ports fill IPv4/port/slot; TLS role is set by the sketch after
certificate validation.

A read-only block or `bank.setReadOnly(true)` answers exception 03; a
`WriteValidator` can answer 03/04/06.  Multi-register writes are validated
before any value changes.

### Master-write notification (`onWrite`)

```cpp
#if MODBUS_ENABLE_ON_WRITE  // default 1
typedef void (*WriteCallback)(void* context, Area area, uint16_t address,
                              uint16_t count);
void onWrite(WriteCallback callback, void* context = nullptr);
#endif
```

It runs once per accepted write, after the Modbus response has been sent:

| FC | area | address / count |
|---|---|---|
| 05, 0F | `Area::Coil` | first coil / 1 or quantity |
| 06, 10, 16 | `Area::Holding` | first register / 1 or quantity |
| 17 | `Area::Holding` | **write** range (not the read range) |

It is **not** called for rejected requests (exception/authorization), FC15
files, listen-only mode, `bank.write()`, `bank.update()` or Aggregator updates.
It is called for broadcast and even when the master writes the same value.
The callback runs inside `server.task()` after the response; keep it short, do
not call `server.task()` from it, and it may read/modify the bank.  Example:

```cpp
void onMasterWrite(void*, modbus::Area area, uint16_t address, uint16_t) {
    if (area == modbus::Area::Holding && address == 0) EEPROM.put(0, holding[0]);
}
void setup() { /* ... */ server.onWrite(onMasterWrite); }
```

Set `MODBUS_ENABLE_ON_WRITE=0` to compile out the callback, pointer, context and
call site.  With the macro at 0, `Server::onWrite` does not exist (using it is a
compile error); RAM/flash return to the pre-feature values.  See
[`AVR.md`](AVR.md) for the measured cost and build flags.

`begin()` on a non-serial/TCP port with unit 0 is allowed (unit 0xFF and 0 are
accepted as direct-TCP identifiers where applicable).

## Client

```cpp
typedef void (*Callback)(void* context, Result, const Frame& response);

Client(Port&, Clock clock, uint32_t timeoutMs = 1000);
bool begin();
bool begin(uint32_t baud, uint8_t config);
void task();

void setTimeout(uint32_t);
void setNextTimeout(uint32_t);  // one request; 0 restores the default
bool isSerialLine() const;

uint16_t requestRaw(const Frame&, Callback, void* = nullptr);
bool readHolding(uint8_t unit, uint16_t address, uint16_t count,
                 uint16_t* values, Callback = nullptr, void* = nullptr);
bool readInputRegisters(...);
bool readCoils(... bool* values ...);
bool readDiscreteInputs(... bool* values ...);
bool writeSingle(uint8_t unit, uint16_t address, uint16_t value, ...);
bool writeCoil(uint8_t unit, uint16_t address, bool value, ...);
bool writeCoils(uint8_t unit, uint16_t address, const bool* values,
                uint16_t count, ...);
bool writeHolding(uint8_t unit, uint16_t address, const uint16_t* values,
                  uint16_t count, ...);
bool maskWrite(uint8_t unit, uint16_t address, uint16_t andMask,
               uint16_t orMask, ...);
bool readWriteHolding(...);
bool readFileRecord(...); bool writeFileRecord(...);
bool readFileRecords(uint8_t unit, const FileRecord* records,
                     uint8_t recordCount, uint16_t* values,
                     uint16_t totalWords, ...);
bool writeFileRecords(...);
bool readExceptionStatus(...); bool diagnostics(...);
bool readCommEventCounter(...); bool readCommEventLog(...);
bool reportServerId(...); bool readFifo(...);
bool readDeviceId(...); bool readDeviceIdAll(...);
bool sendOnly(const Frame&);

const ClientStats& stats() const;
Result lastError() const;
uint8_t lastException() const;
Exception lastExceptionCode() const;
void resetStats();
```

- The high-level helpers return `false` for invalid arguments, busy transport,
  full pending table or an immediate send failure.  A send failure is reported
  once via the return value/`lastError()`; the callback is **not** invoked.
- Invalid arguments set `lastError() = InvalidArgument` even though nothing is
  queued.
- For a completed transaction the callback receives `Ok`,
  `ExceptionReceived`, `BadFrame`, `Timeout` or `ConnectionLost`.
- `Result::ExceptionReceived` means the remote answered with an exception;
  `lastException()` is the raw wire code (01, 02, 03, 04, 05, 06, 08, 0A, 0B).
- `setNextTimeout(ms)` is the per-request override; useful for a slow device
  behind a gateway.
- Serial lines allow one outstanding request.  `discardInput()` is called
  before a new serial send, so a late answer cannot satisfy the next request.
- Broadcast writes (unit 0, FC05/06/0F/10/16) are sent without a response and
  impose a 100 ms turnaround; broadcast reads are rejected as invalid.

### Buffer lifetime and callback contract

`readHolding()` and the other asynchronous helpers only queue the request.  The
`values`, `bits`, `bytes`, `length`, `count` and `records` pointers must stay
valid until the callback fires or the request times out.  A local array in a
function that returns before `task()` is **not** valid.  Use a member, a static
buffer or an application-owned ring.

For a broadcast write the callback (when supplied) runs inside the call, before
it returns, because there is no response; this is documented behaviour, not an
error.  `ClientStats::requests/responses` count logical requests, so FC2B
pagination can send more frames than `requests`.

## DeviceHooks

Override only the optional services you need:

```cpp
virtual Result readFile(uint16_t file, uint16_t record, uint16_t words,
                        uint16_t* out);
virtual Result writeFile(uint16_t file, uint16_t record, uint16_t words,
                         const uint16_t* in);
virtual Result readFifo(uint16_t address, uint16_t* out, uint16_t& count);
virtual uint8_t exceptionStatus();
virtual Result diagnostics(uint16_t subfunction, uint16_t data, uint16_t& out);
virtual Result serverId(uint8_t* out, uint16_t capacity, uint16_t& length);
virtual uint8_t runIndicator();       // 0xFF = ON, 0x00 = OFF
virtual Result additionalData(uint8_t* out, uint16_t capacity, uint16_t& length);
virtual const char* deviceId(uint8_t objectId);
virtual uint8_t deviceIdConformity(); // 0x81/0x82/0x83
```

The legacy `serverId(uint8_t*, uint16_t&)` is still called by the capacity-aware
overload, so existing hooks compile.  FC11 writes Server ID, run indicator and
additional data in APP order.  FC14/15 validate file 1..0xFFFF and record
0..0x270F before calling the hook.

## Ports

All ports implement:

```cpp
bool begin();
void task();
Frame* receive();          // port-owned frame, valid until the next receive
bool send(const Frame&);
bool connected();
bool isSerialLine(); bool isAsciiLine();
const PortStats& stats(); void resetStats();
void setAsciiDelimiter(uint8_t);
bool configureSerial(uint32_t baud, uint8_t config);
bool peerInfo(uint32_t peer, PeerInfo&);
void discardInput();
```

While a frame is pending, `task()` does not read over it; the pointer is stable
until `receive()` returns it.  This is the MF-31 contract for the in-place O1
buffer.

### RtuPort / AsciiPort

```cpp
RtuPort(Stream&, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
RtuPort(HardwareSerial&, ...);   // Arduino only
AsciiPort(Stream&, ...);
AsciiPort(HardwareSerial&, ...); // Arduino only
void setBaudrate(uint32_t);
void setInterFrameTime(uint32_t microseconds);
void setInterCharacterTimeout(uint32_t milliseconds); // ASCII
```

RTU uses CRC-16, 4..256 byte ADUs, t3.5 framing and a t1.5 intra-frame guard.
`send()` waits for t3.5 silence before driving DE/RE.  ASCII uses `:` + hex +
LRC + CR + end delimiter (default LF), 7 data bits/even parity at the sketch
level.  `configureSerial()` only works when the port was constructed from a
`HardwareSerial`; otherwise configure the UART in the sketch.

### TcpServerPort / TcpClientPort

```cpp
TcpServerPort<SERVER, CLIENT, bool SECURE = false>(
    uint16_t port, uint32_t frameTimeoutMs = 1000, uint32_t idleTimeoutMs = 0);
TcpClientPort<CLIENT>(uint32_t frameTimeoutMs = 1000);
bool connect(IPAddress, uint16_t port);
void disconnect();
void onAccept(AcceptCallback, void* context = nullptr);
void setPeerRole(uint8_t slot, uint8_t role);
CLIENT* clientAt(uint8_t slot);
```

MBAP length 2..254, protocol id 0; partial frames are buffered, idle/partial
timeouts close the connection, the oldest idle slot is reused when full.  TCP
uses transaction ids and allows several pending requests.  `peerInfo` returns
the remote IPv4/port/slot; `onAccept`/`setPeerRole` let a TLS server bind a role
to the connection before the first request.

### TlsPort

`TlsClient` on ESP32/ESP8266; `TlsServer` on ESP8266 BearSSL.  Experimental:
role extraction, ESP32 server and OpenSSL peer tests are pending.  See
[`TLS.md`](TLS.md).  Never call `setInsecure()` in production.

## Gateway

```cpp
Gateway(Port& downstream, Port& upstream, Clock clock,
        uint32_t timeoutMs = 1000);
bool begin();
bool addRoute(uint8_t downstreamUnit, uint8_t upstreamUnit);
void task();
```

Unknown unit is silent on serial and 0A on TCP.  Broadcast is forwarded but not
answered; it requires an explicit `addRoute(0, targetUnit)` (the broadcast
address is always sent as unit 0), and broadcasts that do not fit the 4-entry
queue are dropped silently.  Upstream exceptions are forwarded unchanged; upstream timeout is 0B,
send failure 04, full queue/busy 06.  TCP→serial requests use a bounded FIFO.

## Aggregator

```cpp
Aggregator(Server& local, Clock clock);
bool addHolding(Client&, uint8_t unit, uint16_t from, uint16_t to,
                uint16_t count, uint32_t periodMs);
void task();
```

Polls holding registers and publishes them into the local server bank.  Only
holding registers are aggregated today.

## Configuration (`Config.h`)

| Macro | Default (AVR) | Default (32-bit) |
|---|---|---|
| `MODBUS_MAX_PENDING` | 2 | 8 |
| `MODBUS_MAX_TCP_CLIENTS` | 4 | 4 |
| `MODBUS_MAX_ROUTES` | 4 | 4 |
| `MODBUS_MAX_SLAVES` | 4 | 4 |
| `MODBUS_ENABLE_FILE_RECORDS` | 0 | 1 |
| `MODBUS_ENABLE_DEVICE_ID` | 0 | 1 |
| `MODBUS_ENABLE_DIAGNOSTICS` | 0 | 1 |
| `MODBUS_ENABLE_ON_WRITE` | 1 | 1 |

On ATmega328P/168, re-enabling an optional group emits a `#warning` because it
competes with the sketch for 2 KB of RAM.  Define the macro before including the
library or in `build_flags`.
`MODBUS_ENABLE_ON_WRITE=0` removes `Server::onWrite` and costs zero RAM/flash;
it is the only optional switch that does not emit an AVR `#warning`.

## Errors

`Result` is the local status space; `Exception` is the wire code.  See
[`ERRORS.md`](ERRORS.md) for the mapping and the write policy.
