# AVR / Arduino Nano memory budget

Target: ATmega328P (Arduino Nano/Uno), 2048 bytes RAM, 32 KB flash.
Measurements are from `avr-g++ -fstack-usage -fno-lto -Os` with the default
`Config.h` for `__AVR_ATmega328P__`.  `scripts/avr_budget.sh` rebuilds both
variants in CI and fails above 1600 B static / 400 B worst frame.

## Server (RTU, one UART)

| Item | Bytes |
|---|---:|
| Static RAM (`RtuServer` equivalent) | 652 / 2048 |
| Free RAM for stack | 1396 |
| `Pdu::process` frame | 90 |
| `Server::task` frame | 45 |
| `RtuPort::parse` frame | 7 |
| Worst call chain | 90 |

The server keeps no request frame of its own: `RtuPort` receives directly into
its single `Frame` and `Server` processes it in place.  File records are
compiled out by default on the 328P.  `RegisterBank` stores only user block
descriptors; this example uses a 32-value holding array.  The `RtuServer`
example with 2 holding + 1 coil measures 664 B.

## ASCII (one UART)

| Variant | Static RAM |
|---|---:|
| ASCII server | 663 B |
| ASCII client | 990 B |

ASCII is streamed directly into one `Frame` (no 512/256 B scratch buffers).

## Client (RTU, one UART)

| Item | Bytes |
|---|---:|
| Static RAM (`RtuClient` equivalent) | 979 / 2048 |
| Free RAM for stack | 1069 |
| `Client::task` frame | 36 |
| `Client::submit` frame | 27 |
| `RtuPort::parse` frame | 7 |

The client keeps only a request frame; responses are processed in the port's
frame.  It fits with more margin than before, but do not add large local
buffers to the client path.

## Configuration

Override in the build or before including the library:

```cpp
#define MODBUS_MAX_PENDING 2
#define MODBUS_ENABLE_FILE_RECORDS 0
```

Raise the limits on Mega 2560 or 32-bit boards.  TCP examples require a network
stack and are not targeted at the Nano; TLS is physically out of scope for
8-bit AVR.
