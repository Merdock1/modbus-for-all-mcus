# AVR / Arduino Nano memory budget

Target: ATmega328P (Arduino Nano/Uno), 2048 bytes RAM, 32 KB flash.
Measurements are from `avr-g++ -fstack-usage -fno-lto -Os` with the default
`Config.h` for `__AVR_ATmega328P__`.  `scripts/avr_budget.sh` rebuilds both
variants in CI and fails above 1600 B static / 400 B worst frame.

## Server (RTU, one UART)

| Item | Bytes |
|---|---:|
| Static RAM (`RtuServer` equivalent) | 664 / 2048 |
| Free RAM for stack | 1384 |
| `Pdu::process` frame | 90 |
| `Server::task` frame | 6 |
| `RtuPort::parse` frame | 7 |
| Worst call chain | 90 |

The server keeps no request frame of its own: `RtuPort` receives directly into
its single `Frame` and `Server` processes it in place.  File records are
compiled out by default on the 328P.  `RegisterBank` stores only user block
descriptors; this example uses a 32-value holding array.  The `RtuServer`
example with 2 holding + 1 coil measures 676 B.

## ASCII (one UART)

| Variant | Static RAM |
|---|---:|
| ASCII server | 676 B |
| ASCII client | 991 B |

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

The educational `RtuClient`/`AsciiClient` examples add a polling timer and an
LED result indicator: 984 B and 996 B respectively.  The table above is the
minimal budget harness.

## Easy layer and named registers (2026-12-03, Uno)

| Sketch | RAM | Flash |
|---|---:|---:|
| `RtuServer` with named registers | 680 B | 10994 B |
| `RtuServerOnWrite` | 682 B | — |
| `EasyRtuSlave` (`ModbusEasy.h`) | 700 B | 11162 B |
| `EasyRtuMaster` (4-line table) | 1099 B | 13596 B |
| `EasyRtuSlave` on Blue Pill | 1876 B | 22668 B |

- A named reference (`uint16_t& x = arr[N];`) costs **0 B**.
- A `modbus::Coil` costs **2 B** of RAM each.
- The easy slave costs **20 B** more than `RtuServer` (limit set by the
  instruction was 24 B).  A poll line costs about 32 B in this example
  (table of 4 lines + entry state).
- `MODBUS_EASY_POLLS` and `MODBUS_EASY_BLOCKS` size the table and the bank
  slots; lowering them to 2 saves RAM on a Nano.

## Diagnostic texts (F-1)

`modbus::toString()` returns `modbus::Text`: on AVR the literals stay in flash
(`F()`), so reading a diagnostic copies nothing to RAM.

| Uno program | RAM |
|---|---:|
| Minimal sketch | 11 B |
| Same sketch that calls `toString()` | 12 B |

Measured delta: **1 B**.  `scripts/avr_budget.sh` enforces a 16 B limit, so a
regression that copies the strings (which is what happens if a sketch wraps the
result in `String`) fails CI.  On AVR, `Serial.print(toString(r))` **does** build
a `String` internally (about 177 B of RAM in the same sketch): print through a
`modbus::Text`, or keep the result out of `String`.

## Configuration

Override in the build or before including the library:

```cpp
#define MODBUS_MAX_PENDING 2
#define MODBUS_ENABLE_FILE_RECORDS 0
```

Raise the limits on Mega 2560 or 32-bit boards.  TCP examples require a network
stack and are not targeted at the Nano; TLS is physically out of scope for
8-bit AVR.

## `onWrite` cost and switch

The optional master-write notification is enabled by default everywhere.  On an
Arduino Uno with `RtuServer`:

| `MODBUS_ENABLE_ON_WRITE` | RAM | Flash |
|---|---:|---:|
| `1` (default) | 676 B | 10670 B |
| `0` | 672 B | 10440 B |

The feature costs **4 B RAM and 230 B flash** when enabled.  With `0` the
callback typedef, pointer, context and call site are not compiled; sizes return
to the pre-feature values and `Server::onWrite` does not exist (using it is a
compile error).

Disable it with PlatformIO:

```ini
build_flags = -DMODBUS_ENABLE_ON_WRITE=0
```

In the Arduino IDE, edit `src/modbus/Config.h` and set the default to 0 (or use
a build property that defines it before the library is included).  The
`scripts/avr_budget.sh` also builds a server with the switch at 0.
