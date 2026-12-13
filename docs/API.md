# API reference — 5.0.0-beta.3

All public types live in `namespace modbus`.  Include `modbus/Modbus.h` for the
core/services and the transport header you use (`modbus/RtuPort.h`,
`modbus/AsciiPort.h`, `modbus/TcpPort.h`, `modbus/TlsPort.h`).  The root
`ModbusForAllMCUs.h` includes the core and services.

## Named registers

Registers are plain arrays owned by the sketch.  Name them with an enum inside
a namespace per area, and bind C++ references so the loop reads like the
application.  References cost **0 bytes** on AVR; a `modbus::Coil` costs 2 bytes.

```cpp
namespace HR   { enum : uint16_t { AnalogIn, Seconds, Setpoint, Count }; }
namespace COIL { enum : uint16_t { Led, Alarm, Count }; }

uint16_t holdingValues[HR::Count];
uint16_t coilValues[COIL::Count];

uint16_t& analogIn = holdingValues[HR::AnalogIn];   // declare after the array
modbus::Coil led(coilValues[COIL::Led]);            // behaves like a bool

void loop() {
    server.task();
    analogIn = analogRead(A0);                     // sketch -> master
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);   // master -> sketch
}
```

- Addresses are zero-based: the first name of an area is address 0.
- With a block that starts elsewhere, the name is the position inside the block
  and the Modbus address is `first + name`.
- A reference or a `Coil` binds to an element of an array the sketch owns.  For
  a bank whose storage the library owns (`StaticBank`), use
  `uint16_t& x = *bank.pointer(modbus::holding(2));`.
- No `HoldingRef`/`CoilRef` classes exist on purpose: they cost memory and look
  the address up on every access.

## Easy layer

`#include <ModbusEasy.h>` wraps the serial case in two objects.  It adds no
protocol logic; each call ends in `RegisterBank`, `RtuPort`, `Server`, `Client`
or `PollTable`.

```cpp
enum : uint16_t { ANALOG_IN, SETPOINT, TOTAL };
uint16_t reg[TOTAL];
ModbusRtuSlave slave(Serial, 1);

void setup() { slave.holding(0, reg, TOTAL); slave.begin(9600); }
void loop()  { slave.task(); reg[ANALOG_IN] = analogRead(A0); }
```

| `ModbusRtuSlave` | Meaning |
|---|---|
| `ModbusRtuSlave(HardwareSerial&, uint8_t id, int16_t dePin = -1)` | Owns UART, port, bank and server |
| `ModbusRtuSlave(Stream&, uint8_t id, uint32_t baud, int16_t dePin = -1)` | Stream already opened by the sketch |
| `holding(first, values, count)` | FC03/06/10/17 map |
| `coils(first, values, count)` | FC01/05/0F map |
| `inputs(first, values, count)` / `discretes(...)` | FC04 / FC02, read-only for the master |
| `begin(baud = 9600, config = SERIAL_8E1)` | Configure UART and start; `false` on a bad address.  `config` is `uint32_t`: on STM32 `SERIAL_8E1` is 1041 |
| `begin(baud, config, rxPin, txPin)` | ESP32 only: the same, on the given UART pins |
| `task()` | Serve the bus; never put `delay()` around it |
| `errorCount()` | CRC + framing errors seen on the bus |
| `onWrite(callback)` | Once per accepted master write |
| `server()`, `bank()` | Full API when needed |

| `ModbusRtuMaster` | Meaning |
|---|---|
| `ModbusRtuMaster(HardwareSerial&, int16_t dePin = -1, uint32_t timeoutMs = 1000)` | Owns UART, port, client and table |
| `begin(baud = 9600, config = SERIAL_8E1)` | Configure UART and start the table |
| `begin(baud, config, rxPin, txPin)` | ESP32 only: the same, on the given UART pins |
| `readHolding/readInputs/readCoils/readDiscretes(id, address, count, buffer, everyMs)` | Add a polling line, returns its index or -1 |
| `writeHolding/writeCoils(id, address, count, buffer, everyMs)` | Writes to unit 0 are broadcast: sent once, no answer.  `ok()` means it left this device.  While the 100 ms turnaround runs, another broadcast stays queued (no failure); if the link is lost, that request ends (`pending()` false, `lastResult()` `ConnectionLost`) until the next `request()` |
| `request(line)` | Run this line as soon as the bus is free: the only turn of an on-demand line, one extra turn of a periodic one (then its period goes on).  The answer arrives in `ok()` / `lastResult()` |
| `pending(line)` | `true` from `request()` until the answer or the time-out of that turn arrives; then `ok()` / `lastResult()` describe it |
| `task()` | Completes the pending exchange and starts the next; no waiting for replies |
| `ok(line)`, `fails(line)`, `lastResult(line)` | Per-line data quality |
| `client()` | Full API when needed |

Polling rules: one transaction at a time, round-robin between lines (a fast
line cannot starve a slow one), `everyMs = 0` means on demand, a line that
fails `MODBUS_EASY_SLOW_AFTER` times in a row is polled at most every
`MODBUS_EASY_SLOW_MS` until it answers (it is never stopped), and a `Busy`
rejection is retried without counting a failure.  `request()` does not count:
calls made before the line goes out merge into one turn, and a call made while
the line is on the bus adds one more turn after it.  For each order that must
reach the slave, wait until `pending()` is `false` and check `ok()` before the
next `request()` (as `EasyRtuMaster` does).  Sizes: `MODBUS_EASY_POLLS`
lines and `MODBUS_EASY_BLOCKS` blocks, 4 each by default.

> **Stream variant.** The `Stream&` constructor keeps no UART handle: the
> sketch owns the port, its speed and its pins.  `begin(baud, config)` on that
> variant records `baud` for the frame timing (t3.5, character time) and then
> starts the transport; it cannot change the UART configuration, so set the
> speed and format on the Stream itself.

When the sketch needs TCP, TLS, several ports, gateways or the aggressive
memory control, use the full API below.  `ModbusEasy.h` sits on top of it and
nothing prevents mixing them.

### Serial pins and parity

`begin(baud, config)` configures a `HardwareSerial`.  With a `Stream&`
(`SoftwareSerial`, or a port the sketch opened) the library cannot set the
format: the byte rate is recorded for the frame timing, but the sketch owns the
parity.  `SoftwareSerial` on AVR is always **8N1**, while Modbus RTU asks for
8E1, or 8N2 without parity (8N1 is outside MODBUS over Serial Line V1.02,
2.5.1), so every device of that bus has to be at 8N1: use it for learning and bench
tests, not for a real bus.  Speed limits measured on a Nano are in [AVR.md](AVR.md)
(no errors up to 57600 in the last run).  See
[PINS.md](PINS.md) for the pins of each board.

## `modbus::Coil`

```cpp
class Coil {
    explicit constexpr Coil(uint16_t& storage);
    operator bool() const;                       // non-zero is true
    Coil& operator=(bool value);                 // stores exactly 1 or 0
    Coil& operator=(const Coil& other);          // copies the value
};
```

It binds to its element when declared, so it cannot be left unbound.  Cost: 2 B
of RAM per `Coil` on AVR, nothing when unused.  Works for coils and discrete
inputs.

## `modbus::Text`

`toString(Result)` and `toString(Exception)` return `modbus::Text`: on AVR a
flash string (`F()`), elsewhere `const char*`.  `Serial.print(toString(r))`
works everywhere.  On AVR a `const char*` variable no longer accepts it; use
`modbus::Text`.  Do not wrap it in `String`: that copies the text to RAM.

### Starting a TCP port on ESP32

Open the network port only after the network stack is up.  On ESP32, calling
`TcpServerPort::begin()` (directly or through `Gateway::begin()`) before
`WiFi.status() == WL_CONNECTED` aborts in a reboot loop:

```
assert failed: tcpip_send_msg_wait_sem IDF/components/lwip/lwip/src/api/tcpip.c
```

Construct the port as a global (it stores the port number), connect WiFi in
`setup()`, and call `begin()` afterwards.  This was measured on an
ESP32-WROOM-32 (2026-12-05).

### When the upstream slave does not answer

A `Gateway` reports exception **0x0B** (Gateway Target Failed to Respond) to the
TCP client, which is what the Modbus specification requires.  The gateway keeps
serving other units; it does not hang and does not invent a response.  Verified
on hardware by removing the RTU slave while a TCP client was polling.

## RegisterBank

```cpp
enum class BlockAccess : uint8_t { ReadWrite, ReadOnly };

class RegisterBank {
  struct Block { Area area; uint16_t start; uint16_t* values;
                 uint16_t count; BlockAccess access; };

  RegisterBank();                                   // empty, nothing can be mapped
  template <size_t N> RegisterBank(Block (&blocks)[N]);   // capacity = N, taken from the array
  RegisterBank(Block* blocks, uint8_t capacity);    // storage that is not an array

  bool addHolding(uint16_t first, uint16_t* values, uint16_t count,
                  BlockAccess = BlockAccess::ReadWrite);
  bool addCoils(uint16_t, uint16_t*, uint16_t, BlockAccess = BlockAccess::ReadWrite);
  bool addInputs(uint16_t, uint16_t*, uint16_t);
  bool addDiscretes(uint16_t, uint16_t*, uint16_t);
  uint16_t* pointer(Address);          // owner-side storage, nullptr if unmapped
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
- `checkWrite` returns `IllegalAddress` for an unmapped address or a
  read-only/locked block, or the validator's result.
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
bool setUnit(uint8_t);  // serial: 1..247 only; TCP: 0 = every unit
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

> **Security warning.**  `onAuthorize` and `onAuthorizePeer` receive only the
> *first* address of the request, never the count.  A policy written with them
> ("registers from 100 up are read-only") can be bypassed by asking for address
> 99 with a count that reaches into 100..108.  They are kept for compatibility;
> for any access control by range use `onAuthorizeRequest`, which receives
> `readAddress/readCount` and `writeAddress/writeCount`.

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

A read-only block or `bank.setReadOnly(true)` answers exception 02: for a
write, that address is "not an allowable address" (APP V1.1b3, section 7).
Exception 03 is kept for a malformed request; the same section says it does
not mean that a value submitted for storage is outside what the application
expects.  Multi-register writes are validated before any value changes.

`WriteValidator` returns any `Result` and the server sends it as is.  The
protocol has no exception for "value refused by an application rule": 04 is an
unrecoverable failure and 06 means busy, retransmit later.  Return 06 only when
the device is really busy for a while and 04 only for a real failure.  To
refuse a value by a rule, accept the write and report the refusal in a status
register that the master reads, or clamp the value in the application.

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
#if defined(ARDUINO)
explicit Client(Port&);              // millis + 1000 ms
#endif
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
  queued.  On a serial line that includes a request to unit 248-255 (reserved,
  MODBUS over Serial Line V1.02, 2.2) and a broadcast (unit 0) that is not a
  write.
- Over TCP a response is matched by transaction identifier and unit.  For a
  request to unit 0xFF (a server directly on TCP/IP) the unit of the response
  is not checked: the Implementation Guide V1.0b, 4.4.1.3, says it "is not
  significant ... and must be discarded".  Any other unit (through a gateway)
  must come back the same.
- An exception response must be exactly two bytes (function code with bit 7
  set, exception code); anything else is `BadFrame` (APP V1.1b3, 7).
- For a completed transaction the callback receives `Ok`,
  `ExceptionReceived`, `BadFrame`, `Timeout` or `ConnectionLost`.
- `Result::ExceptionReceived` means the remote answered with an exception;
  `lastException()` is the raw wire code (01, 02, 03, 04, 05, 06, 08, 0A, 0B).
- `setNextTimeout(ms)` is the per-request override; useful for a slow device
  behind a gateway.
- Serial lines allow one outstanding request.  `discardInput()` is called
  before a new serial send, so a late answer cannot satisfy the next request.
- Broadcast writes (unit 0, FC05/06/0F/10/15/16) are sent without a response and
  impose a 100 ms turnaround (Serial Line V1.02, 2.4.1), counted from the moment
  `send()` returns, that is, after the last character has left the UART; with
  `MODBUS_RTU_BACKGROUND_TX=1` a broadcast still takes the blocking path for that
  reason.  A `Port` of your own must do the same for unit 0.  Broadcast reads are
  rejected as invalid.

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
virtual uint8_t deviceIdConformity(); // 0x81/0x82/0x83; default: from deviceId()
```

The legacy `serverId(uint8_t*, uint16_t&)` is obsolete: the capacity-aware
overload still calls it so existing hooks compile, but it receives no capacity
and a hook that writes more than 249 bytes overruns the frame.  Implement the
three-argument overload.  FC11 writes Server ID, run indicator and additional
data in APP order.  FC14/15 validate file 1..0xFFFF and record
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
enum class DePolarity : uint8_t { ActiveHigh, ActiveLow };

RtuPort(Stream&, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
RtuPort(Stream&, int16_t dePin, DePolarity polarity, uint32_t baud = 9600);
RtuPort(HardwareSerial&, ...);   // Arduino only
AsciiPort(Stream&, ...);
AsciiPort(HardwareSerial&, ...); // Arduino only
void setBaudrate(uint32_t);
void setInterFrameTime(uint32_t microseconds);
void setInterCharacterTimeout(uint32_t milliseconds); // ASCII

// MAX485-style modules bring DE and RE out separately.  DE alone is not enough:
// RE held high keeps the receiver off, and the port hears nothing.  This drives
// both lines together: transmit => DE asserted and RE released, receive => the
// opposite.  reDirect follows the same sense as deDirect.
void setReceiverEnablePin(int16_t rePin, bool reDirect = false);

// Only when the library is built with MODBUS_RTU_BACKGROUND_TX=1 (see PROTOCOL.md):
bool transmitting() const;   // RtuPort: a frame is still leaving the UART
```

RTU uses CRC-16, 4..256 byte ADUs, t3.5 framing and a t1.5 intra-frame guard.
Both timers are the ones of *MODBUS over Serial Line* V1.02, 2.5.1.1: 3.5 and 1.5
character times up to 19200 Bps, and the fixed 1.750 ms and 750 us above it.
The same document sets the serial format: the default is even parity (8E1 in RTU,
7E1 in ASCII), and "the use of no parity requires 2 stop bits" (8N2, 7N2).  The
library does not open the UART, the sketch does, so that choice is the sketch's:
the examples use `SERIAL_8E1`.  SoftwareSerial can only do 8N1, one stop bit
short of the document; it works against most adapters, but say so when a bus
with SoftwareSerial nodes misbehaves.
`send()` waits for t3.5 silence before driving DE/RE.  ASCII uses `:` + hex +
LRC + CR + end delimiter (default LF), 7 data bits/even parity at the sketch
level.  `configureSerial()` only works when the port was constructed from a
`HardwareSerial`; otherwise configure the UART in the sketch.

**Timing.**  Writing a serial frame is synchronous inside `send()` (and so
inside `task()`): the bytes leave at the configured baud rate and the call
returns after the last one.  A maximum 256-byte ADU takes about 290 ms at
9600 bps, and a 10-byte response about 9 ms.  No call waits for a reply; the
timeout is checked later, on the following `task()` calls.

### TcpServerPort / TcpClientPort

```cpp
TcpServerPort<SERVER, CLIENT, bool SECURE = false>(
    uint16_t port, uint32_t frameTimeoutMs = 1000, uint32_t idleTimeoutMs = 0,
    uint32_t evictIdleMs = 0);
TcpClientPort<CLIENT>(uint32_t frameTimeoutMs = 1000);
bool connect(IPAddress, uint16_t port);
void disconnect();
void onAccept(AcceptCallback, void* context = nullptr);
void setPeerRole(uint8_t slot, uint8_t role);
CLIENT* clientAt(uint8_t slot);
```

`disconnects()` counts connections the server had to drop, so a bench run can tell a
quiet peer from a broken one.

**Nagle is off.**  Both `TcpServerPort` (on accept) and `TcpClientPort` (on connect)
call `setNoDelay(true)` when the client type has it, found by compile-time detection so
any other client compiles unchanged.  Without it a small request or response can wait
for tens of milliseconds: measured on an ESP8266 server, one connection, the median went
from 50.1 ms to 5.4 ms, and on an ESP32-S3 client from about 312 ms to 46 ms.

MBAP length 2..254, protocol id 0; partial frames are buffered and idle/partial
timeouts close the connection.  `task()` accepts at most `kMaxTcpClients` new
connections per call.  When every slot is busy and one more client connects,
the oldest unused connection is closed to make room, as the Messaging
Implementation Guide recommends (V1.0b, 4.2.1).  "Unused" means not in the
middle of a request and silent for at least `evictIdleMs`; the default 0 means
any connection that is not mid-request.  `setEvictIdleMs(30000)` keeps the slot
of a client that talked in the last 30 s and refuses the new one instead;
`setEvictIdleMs(kNeverEvict)` refuses every extra connection.  `evictions()`
counts the closes, `stats().overrunErrors` the refusals.

Three more points follow the same guide.  A server reached directly over TCP
answers Unit Identifier 0xFF and 0 as well as its own unit, and returns the value
it received (4.4.1.2).  A message whose Protocol Identifier is not 0 is discarded
by its length and the connection stays up (4.4.2.2); only a length outside 2..254
closes it, because the stream cannot be resynchronised.  And accepted and outgoing
connections get TCP keep-alive where the core offers it (ESP8266, ESP32), with the
guide's figures: two hours idle, a probe every 75 s, eight probes (4.3.2);
`setKeepAlive(idleSeconds, intervalSeconds, probes)` changes them and
`setKeepAlive(0)` turns it off.  TCP uses
transaction ids and allows several pending requests.  `peerInfo` returns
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
#if defined(ARDUINO)
Gateway(Port& downstream, Port& upstream);   // millis + 1000 ms
#endif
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
bool addInput(Client&, uint8_t unit, uint16_t from, uint16_t to,
              uint16_t count, uint32_t periodMs);
void task();
```

Polls slaves and publishes a copy in the local server bank, each value in the same
table it has on the slave (APP V1.1b3, 4.3): `addHolding()` reads holding registers
(FC03) into holding registers, `addInput()` reads input registers (FC04) into input
registers.  The destination block must exist in that table; a holding mirror is
usually `BlockAccess::ReadOnly`, so a remote write answers 02.  The MODBUS documents
define no "aggregator": it is an application of `Server` and `Client`.  To let a TCP
master read and write the slaves themselves, use `Gateway`.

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
| `MODBUS_EASY_POLLS` | 4 | 4 |
| `MODBUS_EASY_BLOCKS` | 4 | 4 |
| `MODBUS_EASY_SLOW_AFTER` | 3 | 3 |
| `MODBUS_EASY_SLOW_MS` | 5000 | 5000 |

`MODBUS_SMALL_RAM` is the switch that decides the AVR defaults above: it reads
`RAMEND - RAMSTART <= 2048`, so it follows the part's real RAM instead of its name. That
is what makes a 2 KB clone with a different chip name behave like a 2 KB part. Set it
yourself only to override that measurement.

On ATmega328P/168, re-enabling an optional group emits a `#warning` because it
competes with the sketch for 2 KB of RAM.  Define the macro in the build --
`build_flags` in PlatformIO, `--build-property` in arduino-cli, or a `build_opt.h`
next to the sketch in the Arduino IDE.  A `#define` in the sketch itself does not
reach the library and leaves the two with different definitions of the same class;
see [AVR.md](AVR.md#configuration).  The same goes for the sizes in the table
(`MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`, `MODBUS_MAX_SLAVES`,
`MODBUS_GATEWAY_PENDING`): a `#define` of them in the sketch is refused at link time.
`MODBUS_ENABLE_ON_WRITE=0` removes `Server::onWrite` and costs zero RAM/flash;
it is the only optional switch that does not emit an AVR `#warning`.

## Errors

`Result` is the local status space; `Exception` is the wire code.  See
[`ERRORS.md`](ERRORS.md) for the mapping and the write policy.
