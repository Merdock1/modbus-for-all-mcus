# AVR / Arduino Nano memory budget

Target: ATmega328P (Arduino Nano/Uno), 2048 bytes RAM, 32 KB flash.
Measurements are from `avr-g++ -fstack-usage -fno-lto -Os` with the default
`Config.h` for `__AVR_ATmega328P__`.  `scripts/avr_budget.sh` rebuilds both
variants in CI and fails above 1600 B static / 400 B worst frame.

## Server (RTU, one UART)

| Item | Bytes |
|---|---:|
| Static RAM (`RtuServer` equivalent) | 666 / 2048 |
| Free RAM for stack | 1380 |
| `Pdu::process` frame | 90 |
| `Server::task` frame | 6 |
| `RtuPort::parse` frame | 7 |
| Worst call chain | 90 |

The server keeps no request frame of its own: `RtuPort` receives directly into
its single `Frame` and `Server` processes it in place.  File records are
compiled out by default on the 328P.  `RegisterBank` stores only user block
descriptors; the examples use a 32-value holding array.  The figure above
(666 B) is the one CI measures: `scripts/avr_budget.sh`, with one holding register.

## ASCII (one UART)

| Variant | Static RAM |
|---|---:|
| ASCII server | 677 B |
| ASCII client | 995 B |

ASCII is streamed directly into one `Frame` (no 512/256 B scratch buffers).

## Client (RTU, one UART)

| Item | Bytes |
|---|---:|
| Static RAM (`RtuClient` equivalent) | 984 / 2048 |
| Free RAM for stack | 1065 |
| `Client::task` frame | 36 |
| `Client::submit` frame | 27 |
| `RtuPort::parse` frame | 7 |

The client keeps only a request frame; responses are processed in the port's
frame.  It fits with more margin than before, but do not add large local
buffers to the client path.

The educational `RtuClient`/`AsciiClient` examples add a polling timer and an
LED result indicator: 988 B and 999 B respectively (Nano, 2026-12-12).  The table above is the
minimal budget harness.

## Easy layer and named registers (2026-12-03, Uno)

| Sketch | RAM | Flash |
|---|---:|---:|
| `RtuServer` with named registers | 680 B | 10994 B |
| `RtuServerOnWrite` | 682 B | — |
| `EasyRtuSlave` (`ModbusEasy.h`) | 700 B | 11162 B |
| `EasyRtuMaster` (4-line table) | 1099 B | 13596 B |
| `EasyRtuSlave` on Blue Pill | 1876 B | 22668 B |

Measured again on 2026-12-12, after the pair was aligned and the master got its
confirmed command with retries: `EasyRtuSlave` 704 B / 11340 B, `EasyRtuMaster` 1076 B /
14228 B on a Uno.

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

The optional groups are chosen with macros, and those macros have to reach **every compilation
unit of the library**, not only the sketch.  A `#define` at the top of the sketch does **not**
work: the library's `.cpp` files are compiled separately and never see it, so the sketch and the
library end up with different definitions of the same class.  Measured on an Uno, defining
`MODBUS_ENABLE_DIAGNOSTICS 1` in the sketch only:

| Where the macro is defined | `sizeof(modbus::Server)` in the sketch | in the library |
|---|---|---|
| nowhere | 82 B | 82 B |
| sketch only | **147 B** | 82 B |

The function stays off and the sketch reserves the wrong amount of RAM.  In the other direction
-- `#define MODBUS_ENABLE_DIAGNOSTICS 0` in a sketch on a 32-bit board -- the sketch reserves
less than the library writes, which is memory corruption.

Since 2026-12-11 the mistake no longer builds.  `modbus::Server` lives in an inline namespace
named after the switches, so a sketch compiled with other values than the library asks the
linker for a class the library does not have.  Since 2026-12-12 the same holds for the sizes
that set the layout of a class (`MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`,
`MODBUS_MAX_SLAVES`, `MODBUS_GATEWAY_PENDING`) and for `MODBUS_RTU_BACKGROUND_TX`; `RtuPort`,
`Client`, `PollTable`, `Gateway` and `Aggregator` are in the same namespace.  Give them as plain
numbers (`8`, not `(4 * 2)`), since they become part of a name:

```
undefined reference to `modbus::cfg_fr0_id0_dg1_ow1_bt0_mp2_ep4_mr4_ms4_gp2::Server::Server(...)'
```

Read the name as file records, device id, diagnostics, on-write, background RTU transmission,
max pending, easy polls, max routes, max slaves, gateway pending: here the sketch says
diagnostics = 1 and the library was built with 0.  The fix is to move the macro to the build,
as below.  The namespace is a name only; it costs no RAM and no flash (measured on an Uno:
694 B and 11 296 B before and after).

Set the macros where the build sees them.  Tested with the `RtuServer` example on an Arduino
Nano: with the option set this way, FC 08 sub-function 00 answers with an echo; without it, it
answers exception 01.

| Tool | What to write |
|---|---|
| PlatformIO | `build_flags = -DMODBUS_ENABLE_DIAGNOSTICS=1` |
| arduino-cli | `--build-property "compiler.cpp.extra_flags=-DMODBUS_ENABLE_DIAGNOSTICS=1"` |
| Arduino IDE | a file named `build_opt.h` next to the sketch, containing `-DMODBUS_ENABLE_DIAGNOSTICS=1` (IDE 1.8.13 and later) |

The options and what each one costs are in the tables above and in [API.md](API.md).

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
a `build_opt.h` next to the sketch with `-DMODBUS_ENABLE_ON_WRITE=0`).  The
`scripts/avr_budget.sh` also builds a server with the switch at 0.

## How fast SoftwareSerial can go (measured 2026-12-12)

SoftwareSerial is 8N1, outside MODBUS over Serial Line V1.02, 2.5.1 (8E1, or 8N2 without
parity): a bench and learning setup, see [PINS.md](PINS.md).

A Nano with the RS-485 module on SoftwareSerial, FC03 requests one after another, 200 at each
speed: no errors at 9600, 19200, 38400 and 57600 baud; at 115200, 6 of the 200 failed.  Use
57600 as the ceiling for a bus on SoftwareSerial.  The hardware UART has no such limit: the
same test on an STM32F411 and an ESP32-S3 gave 200 of 200 up to 115200.

## The whole function table on a real Nano (measured 2026-12-11)

The `ServerAllFunctions` example, on a Nano with an RS-485 module on SoftwareSerial, answered a
battery of hand-built frames covering every public function code.  Three builds:

| Build | Static RAM | Flash | Free RAM at start | Lowest free RAM during the battery |
|---|---|---|---|---|
| default (optional groups off) | 780 B | 12 064 B | not measured | not measured |
| + `MODBUS_ENABLE_DIAGNOSTICS` + `MODBUS_ENABLE_DEVICE_ID` | 873 B | 13 488 B | not measured | not measured |
| + `MODBUS_ENABLE_FILE_RECORDS` (all three) | 907 B | 14 924 B | 1045 B | **519 B** |

So file records do fit on a 2 KB board: answering a file request takes about 526 B of stack,
and 519 B stay free at the tightest moment.  That is a minimal sketch.  Whatever RAM your own
program uses comes out of those 519 B, so measure before relying on it.
