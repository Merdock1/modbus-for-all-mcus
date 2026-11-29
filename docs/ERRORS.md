# Errors and communication verification

The library returns structured `Result` codes instead of printing log lines.
That keeps the core auditable and lets the application decide whether to log,
retry, raise an alarm or expose a SCADA quality flag.

## Result codes

| Result | Meaning |
|---|---|
| `Ok` | response/operation completed |
| `IllegalFunction` | FC not supported (Modbus exception 01) |
| `IllegalAddress` | register/file/FIFO/object missing (02) |
| `IllegalValue` | quantity, byte count or PDU structure invalid (03) |
| `ServerFailure` | internal failure while processing (04) |
| `BadFrame` | response does not match the request (length/FC/byte count) |
| `Timeout` | no response within the client timeout |
| `Busy` | port/transaction table is busy |
| `CrcError` | RTU CRC mismatch (reported by `PortStats`) |
| `FrameError` | framing error (reported by `PortStats`) |
| `ConnectionLost` | TCP peer disconnected or send failed |
| `ProtocolError` | MBAP protocol id or length invalid |

`toString(Result)` returns a short English description.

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

## Service statistics

`Server`:

```cpp
struct ServerStats { requests, responses, exceptions, ignored; };
server.stats();
server.portStats();
server.onError(callback, context);   // Result + original request
```

`Client`:

```cpp
struct ClientStats { requests, responses, timeouts, exceptions,
                     badFrames, transportErrors; };
client.stats();
client.lastError();
client.resetStats();
```

The `Client` callback receives the result for every completed operation:
success, Modbus exception, `BadFrame`, `Timeout` or `ConnectionLost`.

## What is verified in each transport

RTU (`RtuPort`):
- CRC-16/MODBUS (low byte first), minimum 4 bytes, maximum 256 bytes;
- address/unit filtering is done by `Server`/`Gateway`, not by the port;
- bad CRC and framing errors are counted and the frame is dropped;
- t3.5 silence delimits frames. t1.5 is not enforced by a polled `task()`;
- broadcast (address 0) is flagged; `Server` processes it without response.

TCP (`TcpServerPort`/`TcpClientPort`):
- MBAP transaction id, protocol id 0, length 2..254, unit id;
- partial header/PDU is buffered without blocking;
- partial-frame timeout closes the connection and increments `timeouts`;
- invalid protocol id/length closes the connection and increments
  `protocolErrors`;
- peer disconnect is reflected by `connected()`; pending client requests
  complete with `ConnectionLost`.

Gateway:
- unknown unit -> exception 02 to the downstream master;
- upstream send failure -> exception 04;
- upstream timeout -> exception 0B (device failed to respond);
- response transaction id/unit are restored from the downstream context.

Diagnostics:
- `0x08` 0x00 echo and 0x04 no-response are built in;
- counters 0x0A/0x0B-0x12 come from `DeviceHooks::diagnostics()`; the library
  does not invent counters.
- `0x0B`/`0x0C` serial event counter/log are documented as unsupported
  optional codes.

## What is intentionally not implemented

- Automatic retries: the caller decides; a retry must not duplicate writes.
- Logging/printing: `Result` + stats are returned; the app logs.
- Persistent counters: counters live in RAM and reset on reboot.
- Link-quality estimation (CRC/error rate windows): the raw counters are
  exposed so the application can compute rates.
- TLS handshake errors: blocked until `TlsPort` exists.
