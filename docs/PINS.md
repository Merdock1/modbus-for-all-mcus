# Serial pins per platform

Which UART and which pins to use for Modbus on each supported board.  Every
entry below was checked on real hardware on 2026-12-05, except where the row
says otherwise.

## The rule

Modbus RTU needs one hardware UART.  A board has one "console" UART, usually
the one behind its USB bridge; keep that for logs and give Modbus another one.
When a board has only one UART, the console and the bus must share it and no
logs can be printed while the bus is running.

Cross the lines and share the ground:

```
board A TX ──▶ board B RX
board A RX ◀── board B TX
GND ─────────────── GND
```

GPIO numbers below are for the ESP32 family; `PA2` is STM32 port A pin 2.

## Arduino Nano / Uno (ATmega328P)

| Use | Pins | Object |
|---|---|---|
| Modbus (USB bridge) | D0 = RX, D1 = TX | `Serial` |
| Modbus (second port) | D2 = RX, D3 = TX | `SoftwareSerial` |

- Only one hardware UART.  D0/D1 is it, and it is also the USB console, so
  logs and Modbus cannot share it.
- `SoftwareSerial` is 8N1 only: Arduino cannot set parity on a bit-banged
  port, while Modbus RTU asks for 8E1 (or 8N2 without parity).  Every device of
  that bus must then be at 8N1: fine for learning (docs/GETTING_STARTED.md, A6),
  not for a real bus.
- Measured on a Nano: on 2026-12-12, with the module on D11/D8, 200 of 200
  requests at 9600, 19200, 38400 and 57600 and 6 failures of 200 at 115200
  ([AVR.md](AVR.md)).  An earlier run on 2026-12-05, on D2/D3 and another
  sketch, lost 3 of 100 at 9600 and got nothing at 57600.  The result depends on
  the board and on the sketch; 9600 is the safe choice.
- The board is 5 V.  Do not wire it directly to a 3.3 V board without a level
  shifter or an RS-485 transceiver.

## ESP32-WROOM-32 (DevKit V1)

| Use | Pins | Object |
|---|---|---|
| Console / logs | GPIO1 = TX0, GPIO3 = RX0 | `Serial` (USB bridge) |
| Modbus | GPIO16 = RX, GPIO17 = TX | `Serial1` or `begin(baud, config, rx, tx)` |

- The examples use GPIO18 = RX and GPIO17 = TX, because boards with PSRAM (WROVER,
  ESP32-CAM) take GPIO16; both are `#ifndef MB_RX` / `MB_TX`, so they can be changed.
- UART1 is free and can be routed to any GPIO.  GPIO16/17 is the usual pair and
  the one measured here.
- Avoid GPIO6 to GPIO11 (flash), GPIO0 (boot), GPIO2, GPIO12 and GPIO15
  (strapping), and GPIO34 to GPIO39 (input only).
- `EasyRtuSlave::begin(baud, config, rxPin, txPin)` was verified on this board
  (E7-1): the server answered FC01, FC03, FC05, FC04, FC06 and FC11 correctly,
  and rejected an unmapped coil with exception 02.
- 3.3 V logic.

## ESP32-S3 (DevKit / WROOM-1)

| Use | Pins | Object |
|---|---|---|
| Console / logs (the `COM` port) | GPIO43 = TX0, GPIO44 = RX0 | `Serial` |
| Console (the `USB` port) | GPIO19 = D-, GPIO20 = D+ | USB CDC, not a UART |
| Modbus | GPIO16 = RX, GPIO17 = TX | `Serial1` or the pin overload |

- `TX` and `RX` in `pins_arduino.h` are GPIO43/44 on this family: that is the
  bridge behind the `COM` port, so it is the console.
- The `USB` port is USB, not a UART; it cannot carry Modbus RTU.
- Do not use GPIO26 to GPIO32 when the module has octal PSRAM, nor GPIO3,
  GPIO45 and GPIO46 (strapping).
- Verified: configured as a master on GPIO16/17, it read a STM32F411 slave
  14 times in a row with no errors.
- If the board has both USB ports, connect only one: with both attached the
  port names swap and the console can appear to be dead.

## STM32F411 (WeAct Black Pill, `blackpill_f411ce`)

| Use | Pins | Object |
|---|---|---|
| Console / logs | USB CDC | `Serial` |
| Modbus | **A2 = TX (PA2), A3 = RX (PA3)** | `Serial2` |
| Modbus (alternative) | PA9 = TX, PA10 = RX | `Serial1` |
| Modbus (alternative) | PC6 = TX, PC7 = RX | `Serial6` |

- The F411CE has three USARTs, not six: `Serial1`, `Serial2` and `Serial6`.
  There is no `Serial3`, `Serial4` or `Serial5` on this chip.
- The Arduino STM32 core does **not** instantiate `Serial2` unless the build
  defines `HAVE_HWSERIAL2`.  Without it the link fails with
  `undefined reference to 'Serial2'`.  Add to `platformio.ini`:

  ```ini
  build_flags =
      -DUSBCON -DUSBD_USE_CDC
      -DHAVE_HWSERIAL1 -DHAVE_HWSERIAL2 -DHAVE_HWSERIAL6
      -DPIN_SERIAL2_RX=PA3 -DPIN_SERIAL2_TX=PA2
  ```

- **Do not use PA9 for Modbus** while USB is in use: on this board PA9 also
  gates the USB power path.
- `SERIAL_8E1` is **1041** on STM32, wider than 8 bits.  The library used to
  take the format in a `uint8_t`, which truncated it to 17 (an invalid value).
  Since 2026-12-05 the parameter is `uint32_t` in `Port::configureSerial`,
  `Server::begin`, `Client::begin` and the easy layer.
- **Loading.** DFU over the board's USB works once the board is really in
  DFU: hold **BOOT0**, pulse **NRST**, release BOOT0, then
  `pio run -t upload` with `upload_protocol = dfu`.  Measured on this clone:
  the DFU device appears, but a board whose USB port is behind a weak hub
  disappears again with `device descriptor read/64, error -71`; connecting the
  board straight to the PC fixed it.  An ST-Link V2 over SWD (SWDIO = A13,
  SWCLK = A14, common GND) also works, but it is only needed when the USB path
  fails; both boards must not be powered from two sources at once.
- 3.3 V logic.  Never wire it directly to a 5 V board.

## ESP8266 (NodeMCU)

| Use | Pins | Object |
|---|---|---|
| Console / logs | GPIO1 = TX, GPIO3 = RX | `Serial` |
| Modbus | GPIO1/GPIO3 | `Serial` (but then there is no console) |

- Only one UART, shared with the USB bridge.
- The ESP8266 build keeps `SerialConfig` as an 8-bit enum; the library casts
  the widened format value explicitly.

## Combining boards

| Link | Direct? | Note |
|---|---|---|
| ESP32 <-> ESP32 | yes | both 3.3 V |
| ESP32 <-> STM32 | yes | both 3.3 V, measured |
| ESP32 <-> AVR board | **no** | 5 V on the AVR side, use a shifter or RS-485 |
| STM32 <-> AVR board | **no** | same reason |

## RS-485 transceiver wiring (MAX485 and friends)

A MAX485 has four logic pins on the MCU side: `RO` (receiver out, to the MCU RX), `DI`
(driver in, from the MCU TX), `DE` (driver enable, active high) and `RE` (receiver
enable, active low).  Modules differ in how much of that they expose.

| Module | What to wire | What the sketch does |
|---|---|---|
| Auto-direction (most cheap modules) | `RO` -> RX, `DI` -> TX, VCC, GND. No direction pin. | `RtuPort(serial, -1, ...)` |
| Manual, `DE` and `RE` bridged on the board | `RO`, `DI`, plus the one direction pin | `RtuPort(serial, dePin, ...)` |
| Manual, `DE` and `RE` separate | `RO`, `DI`, `DE` and `RE` | `RtuPort(serial, dePin, ...)` then `setReceiverEnablePin(rePin, false)` |

The last case is the one that catches people: with `RE` left floating the receiver may
stay off, and the port hears nothing at all while transmitting fine.  `setReceiverEnablePin`
drives both lines together, so transmit asserts `DE` and releases `RE`, and receive does
the opposite.

```cpp
SoftwareSerial bus(A2, A3);                       // RO on A2, DI on A3
modbus::RtuPort port(bus, 9, modbus::DePolarity::ActiveHigh, 9600);  // DE = D9
port.setReceiverEnablePin(10, false);             // RE = D10, active low
```

`setReceiverEnablePin` exists on `RtuPort`.  `AsciiPort` does not have it yet, so an
ASCII link with a separate `RE` still needs the two pins bridged in hardware, and the
easy layer (`ModbusRtuSlave`, `ModbusRtuMaster`) does not expose the port, so it cannot
set it either -- use `RtuPort` directly if you need it.

**Measured on the bench** on 2026-12-08 (Nano, MAX485 with `DE` on D9 and `RE` on D10, 9600 8N1): the
auditor battery passes 51 of 51 and a soak of 500 of 500.

## What was not verified on hardware

- RS-485 transceivers and the `DePolarity` switching: the library was tested
  with direct UART links only; no MAX485 was attached.
- TLS: there is no TLS server for ESP32 in the library, so a PC or an ESP8266
  would be needed as the peer.
- Everything else listed above was measured on the boards named in each
  section.
