# Platform levels and feature budget

The same source tree targets all boards, but optional features are compiled out
when they would take resources from the user's sketch.  The goal is that the
protocol leaves room for application code, especially on 2 KB AVRs.

| Feature | ATmega328P (Nano/Uno) | ATmega2560 (Mega) | STM32 / RP2040 / SAMD | ESP8266 / ESP32 |
|---|---|---|---|---|
| RTU server/client | yes | yes | yes | yes |
| ASCII server/client | yes (676/991 B static) | yes | yes | yes |
| TCP | no (no integrated stack) | with Ethernet shield | with Ethernet stack | yes |
| TLS | **no** (physical RAM limit) | no practical | depends on TLS stack | client; server ESP8266 |
| Holding registers | user block (example 32) | user block | user block | user block |
| FC14/15 file records | compiled out | on | on | on |
| FC08 diagnostics | compiled out | on | on | on |
| FC2B device ID | compiled out | on | on | on |
| Frame copies | server: zero (port frame in place); client: one request | same | same | same |
| Dynamic allocation in data path | none | none | none | none |

The RS-485 DE/RE pin is optional: `RtuPort(stream, -1, ...)` is for modules with
automatic direction control; use a GPIO for MAX485-style transceivers.  See
`examples/README.md`.

## Why these defaults

ATmega328P has 2048 B RAM.  `Server` + `RtuPort` + a 32-entry bank measured
**676 B** static, with a smaller worst frame; the RTU client measured **979 B**
and ASCII **676 B server / 991 B client**.  A 128-entry bank alone would consume
768 B and leave no
room for the sketch.  Therefore:

- examples use a 32-value holding block and `MODBUS_MAX_PENDING=2`;
- `MODBUS_ENABLE_FILE_RECORDS=0`;
- `MODBUS_ENABLE_DEVICE_ID=0`;
- `MODBUS_ENABLE_DIAGNOSTICS=0`;
- the compiler emits `#warning` if an application re-enables those features on
  a 328P (they still work, but the user must own the RAM/flash budget).

The board can override any of these macros before including the library.  The
CI `scripts/avr_budget.sh` fails if the RTU/ASCII server/client crosses
1600 B static or 400 B worst stack frame.

## ESP-IDF and RTOS

Native ESP-IDF support is **not implemented**.  The current transports depend on
Arduino `Stream`, `millis()`/`micros()` and `pinMode()`, and do not ship
`CMakeLists.txt` or `idf_component.yml`.

Two options, in order of effort:

1. **Arduino as an ESP-IDF component** (recommended first step).  Keep the
   Arduino core and use the existing examples; document the component
   registration and the UART configuration.  This does not add native IDF
   ports but unblocks ESP-IDF projects today.
2. **Native ports** (a separate project).  Add a small `modbus::hal` layer for
   time, DE/RE GPIO and byte streams; implement `UartPort` over the IDF UART
   driver (RS-485 mode, RX timeout for t3.5) and `SocketPort`/`TlsPort` over
   LwIP/esp-tls.  The core and services do not need to change.

RTOS rules for the current library:

- call every `task()` for one port from a single task;
- the register bank points at application variables: protect multi-register
  values with the application's mutex (`lock`/`unlock` hooks are not built in);
- the transports call `millis()`/`micros()` directly; there is no injectable
  clock in the ports yet;
- no global mutable state is used by the library.

## What is intentionally not on Nano

- TLS and TCP: they need a network stack, certificates and buffers far beyond
  2 KB RAM.
- Full frequency of advanced diagnostics: holding registers and the base
  read/write FCs are the priority.
- Large file-record tables: compile them out; use Mega/32-bit boards.

## Adding a new platform

1. Implement `Port` in `transport/` using only Arduino `Client`/`Server`/`Stream`
   abstractions.
2. Keep `core/` and `services/` free of platform headers.
3. Add the board to `scripts/build_examples.sh` and measure RAM/flash.
4. Record the measured numbers in this file and `docs/AVR.md`.
5. Do not claim a feature for a board unless it compiles and fits with the
   application's reserve.

### ESP32 over WiFi: turn off modem sleep

`WiFi.setSleep(false)` in `setup()`, before the server starts.  Modem sleep parks the
radio between beacons, so a request can wait for the next wake-up.  Measured on an
ESP32-CAM serving Modbus TCP, one connection:

| | median | p95 | p99 | max | stalls over 100 ms |
|---|---|---|---|---|---|
| sleep on (default) | 7.12 ms | 13.76 | 20.56 | 127.3 ms | 1 |
| sleep off | 7.08 ms | 13.38 | 19.22 | 84.8 ms | 0 |

Over 10 000 requests the difference is in the tail, which is where it hurts:

| | throughput | last 500 max | errors |
|---|---|---|---|
| sleep on | 117.6 req/s | **1055.2 ms** | 0 |
| sleep off | 121.5 req/s | **27.2 ms** | 0 |

The median barely moves; the second-long stall goes away.  Any ESP32 that answers Modbus
over WiFi should disable modem sleep -- a server or a gateway.  It costs nothing and it
is a line in the sketch, not in the library.
