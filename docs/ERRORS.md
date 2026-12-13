# Errors and communication verification

The library returns structured `Result` codes instead of printing log lines.
That keeps the core auditable and lets the application decide whether to log,
retry, raise an alarm or expose a SCADA quality flag.

## Result codes

| Result | Meaning |
|---|---|
| `Ok` | response/operation completed |
| `IllegalFunction` | FC not supported (server-generated exception 01; local status 0x20) |
| `IllegalAddress` | register/file/FIFO/object missing, or write to a read-only/locked block (server exception 02; local status 0x21) |
| `IllegalValue` | quantity, byte count or PDU structure invalid (server exception 03; local status 0x22) |
| `ServerFailure` | internal failure while processing (server exception 04; local status 0x23) |
| `ServerBusy` | server busy, retry later; a validator may return it while the device is busy (server exception 06; local status 0x25) |
| `BadFrame` | response does not match the request (length/FC/byte count) |
| `Timeout` | no response within the client timeout |
| `Busy` | port/transaction table is busy |
| `CrcError` | RTU CRC mismatch (reported by `PortStats`) |
| `FrameError` | framing error (reported by `PortStats`) |
| `ConnectionLost` | TCP peer disconnected or send failed |
| `ProtocolError` | MBAP protocol id or length invalid |
| `InvalidArgument` | quantity, unit or broadcast operation not allowed |
| `ExceptionReceived` | a Modbus exception response arrived; use `lastException()` for 01/02/... |

`toString(Result)` returns a short English description.

## Write policy

`RegisterBank::checkWrite()` decides before any value changes:

- missing address -> `IllegalAddress` (wire 02);
- block marked `BlockAccess::ReadOnly`, or `bank.setReadOnly(true)` ->
  `IllegalAddress` (wire 02; APP V1.1b3, section 7: not an allowable address
  for a write);
- optional `WriteValidator` -> its own result, for example `ServerBusy`
  (wire 06, busy: retry later) or `ServerFailure` (wire 04, real failure).
  MODBUS has no exception for a value refused by an application rule; see
  `docs/API.md` for the status-register pattern.

FC05/06/0F/10/16/17 validate the complete request first, so a rejected write
never applies a partial map.  Direct `bank.write()` also refuses read-only
blocks and a locked bank.

## Port statistics

Every `Port` exposes `PortStats` (unless the platform-specific port leaves the
default zero object):

```cpp
struct PortStats {
    uint32_t rxFrames, txFrames;
    uint32_t rxBytes, txBytes;
    uint32_t crcErrors;
    uint32_t framingErrors;
    uint32_t protocolErrors;
    uint32_t timeouts;
};
```

- `RtuPort`: counts bytes, valid frames, CRC errors, frame errors and TX/RX.
- `TcpServerPort`: counts frames, bytes, protocol/length errors, partial-frame
  timeouts and framing errors.
- `TcpClientPort`: same, plus it reports `connected()`.
- `resetStats()` clears counters without touching the connection.
- TCP/TLS: a short write closes the connection and increments
  `protocolErrors`; the stream is never reused after a partial MBAP/PDU.

## Service statistics

`Server`:

```cpp
struct ServerStats { requests, responses, exceptions, ignored; };
server.stats();
server.portStats();
server.onError(callback, context);   // Result + original request
server.onAuthorizePeer(callback, context); // PeerInfo: IPv4, port, slot, TLS, role
```

`Client`:

```cpp
struct ClientStats { requests, responses, timeouts, exceptions,
                     badFrames, transportErrors; };
client.stats();
client.lastError();
client.resetStats();
```

A `Server` does not answer until `begin()` succeeds; a rejected begin keeps it
blocked.  Client helpers set `lastError() = InvalidArgument` on bad arguments,
even when they return before sending.

The `Client` callback receives the result for every completed operation:
success, `ExceptionReceived`, `BadFrame`, `Timeout` or `ConnectionLost`.
`Client::lastException()` carries the raw Modbus exception code (01, 02, 03,
04, 05, 06, 08, 0A, 0B); it is never confused with a local error.

## What is verified in each transport

RTU (`RtuPort`) and ASCII (`AsciiPort`):
- RTU: CRC-16/MODBUS (low byte first), 4..256 bytes; ASCII: LRC, 513 chars max;
- address/unit filtering is done by `Server`/`Gateway`, not by the port;
- bad CRC and framing errors are counted and the frame is dropped;
- t3.5 silence delimits frames; a gap >1.5 characters inside a frame is
  counted as a framing error.  `send()` waits for t3.5 silence before driving
  DE/RE;
- `discardInput()` drops a late answer before a new serial request;
- broadcast (address 0) is flagged; `Server` processes it without response.
- a serial client sends broadcast writes once, waits 100 ms of turnaround, and
  rejects broadcast reads; TCP unit 0 is a normal unit id.

TCP (`TcpServerPort`/`TcpClientPort`):
- MBAP transaction id, protocol id 0, length 2..254, unit id;
- partial header/PDU is buffered without blocking; a header or a PDU that is not complete
  after `frameTimeoutMs` (1 s) closes that connection and counts one timeout;
- partial-frame timeout closes the connection and increments `timeouts`;
- invalid protocol id/length closes the connection and increments
  `protocolErrors`;
- peer disconnect is reflected by `connected()`; pending client requests
  complete with `ConnectionLost`;
- optional idle timeout and oldest-idle slot replacement (M6).

Gateway:
- `Server::onAuthorize` denial -> exception 01 before the PDU is processed;
- serial downstream and unknown unit -> silence, so real slaves on the bus are
  not disturbed; TCP downstream -> exception 0A (gateway path unavailable);
- broadcast is forwarded but never answered;
- upstream send failure -> exception 04;
- upstream timeout -> exception 0B (device failed to respond);
- upstream exceptions are forwarded unchanged (05/06/08/0A/0B included);
- TCP-to-serial requests are queued and serialized; a full queue returns 06;
- response transaction id/unit are restored from the downstream context.

Diagnostics:
- `0x08` 0x00 echo and 0x04 no-response are built in;
- counters 0x0A/0x0B-0x12 come from `ServerState`; `DeviceHooks::diagnostics()`
  is only a fallback when `Pdu` is called without a server state.
- `0x0B`/`0x0C` return status/event/message counters from `ServerState` and
  up to 64 event-log bytes.

## What is intentionally not implemented

- Automatic retries: the caller decides; a retry must not duplicate writes.
- Logging/printing: `Result` + stats are returned; the app logs.
- Persistent counters: counters live in RAM and reset on reboot.
- Link-quality estimation (CRC/error rate windows): the raw counters are
  exposed so the application can compute rates.
- TLS handshake errors: `TlsPort` is experimental; OpenSSL peer tests are
  pending, so handshake failures are not mapped to a stable `Result` yet.
