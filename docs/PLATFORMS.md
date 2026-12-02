# Platform levels and feature budget

The same source tree targets all boards, but optional features are compiled out
when they would take resources from the user's sketch.  The goal is that the
protocol leaves room for application code, especially on 2 KB AVRs.

| Feature | ATmega328P (Nano/Uno) | ATmega2560 (Mega) | STM32 / RP2040 / SAMD | ESP8266 / ESP32 |
|---|---|---|---|---|
| RTU server/client | yes | yes | yes | yes |
| ASCII server/client | yes (908/1234 B static) | yes | yes | yes |
| TCP | no (no integrated stack) | with Ethernet shield | with Ethernet stack | yes |
| TLS | **no** (physical RAM limit) | no practical | depends on TLS stack | client; server ESP8266 |
| Holding registers | user block (example 32) | user block | user block | user block |
| FC14/15 file records | compiled out | on | on | on |
| FC08 diagnostics | compiled out | on | on | on |
| FC2B device ID | compiled out | on | on | on |
| Request/response frames | one each, member storage | same | same | same |
| Dynamic allocation in data path | none | none | none | none |

## Why these defaults

ATmega328P has 2048 B RAM.  `Server` + `RtuPort` + a 32-entry bank measured
**1144 B** static, with a **273 B** worst frame; ASCII measured 908 B server
and 1234 B client.  A 128-entry bank alone would consume 768 B and leave no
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
