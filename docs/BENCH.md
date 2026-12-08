# The bench: boards, wiring and how to reproduce a run

What the hardware look like on the test machine, so a measurement in this
repository can be repeated or questioned.  Measurements themselves live in
`scripts/hw/README.md`; this file is the setup.

## Boards

| Board | MCU | Modbus interface | Console |
|---|---|---|---|
| Arduino Nano | ATmega328P, 2 KB RAM | hardware UART D0/D1 **or** SoftwareSerial D2/D3 | the USB bridge (CH340) |
| ESP32-WROOM-32 | Xtensa LX6 | UART1, GPIO18 (RX) / GPIO17 (TX) | CP2102 on USB, `Serial` |
| ESP32-S3 DevKitC-1 | Xtensa LX7 | UART1, GPIO18/17, behind an RS-485 transceiver | the CH340 "COM" port |
| STM32F411 Black Pill | Cortex-M4, 128 KB RAM | Serial2, A2 (TX) / A3 (RX) | USB CDC |

The bench uses **XY-K485** transceivers: they switch direction on their own, so
the sketches pass `dePin = -1`.  A classic MAX485 with a DE pin is not part of
this setup and is still untested.

## Wiring

The S3 and the F411 are wired **TTL to TTL, with no RS-485 transceiver between
them** (measured 2026-12-06: 1000 of 1000 requests).  An RS-485 pair also works;
the point is that the three wires below are what the bench currently uses.

```
ESP32-S3 (gateway or master)        STM32F411 (slave)
  GPIO17 (TX)  ───────────────────▶  A3 (RX)
  GPIO18 (RX)  ◀───────────────────  A2 (TX)
  GND          ────────────────────  GND          <- required, not optional
  WiFi :502 ◀── the PC
```

A cross of TX/RX and a **common ground**; without the ground nothing arrives and
the receiver sees noise instead.  Both boards are 3.3 V, so no level shifting.

Arduino Nano + MAX485 (slave, manual driver enable, measured 2026-12-08)
  MAX485 DI ──▶ D8    DE ──▶ D9    RE ──▶ D10    RO ──▶ D11
  A/B ──▶ USB-RS485 adapter A/B      GND ── GND
  9600 8N1: SoftwareSerial cannot do parity on AVR.
  `RtuPort::setReceiverEnablePin(10)` drives RE together with DE, so the two pins
  do not have to be bridged.  The board on the bench is an LGT8F328P clone with
  Optiboot at 115200 (atmelavr/nanoatmega328new), not the LGT8F bootloader.

ESP32-WROOM (slave)
  GPIO17 (TX) ──▶ adapter RX   GPIO18 (RX) ◀── adapter TX  GND ── GND
```

Everything is 9600 8E1 on the RS-485 side and 8N1 on SoftwareSerial, which cannot
do parity.  The cables are short; a split frame or a corrupted byte on this bench
is a wiring or firmware-build problem, not a line-length problem.

## Policy: every firmware identifies its board

**Every bench firmware must say which board it is, in two places.**  This is a
working rule, not a suggestion: a log or a capture has to be readable on its own,
and a register map is not an identity.  The ESP32-WROOM and the STM32F411 both
start their holding block at 0x1000, and telling them apart by the map alone cost
hours of chasing a "broken" gateway that was a different board on the wrong
adapter.

| Place | What | Example |
|---|---|---|
| **Holding register 0** | `0xB0xx`, low byte names the board | `0xB004` = STM32F411 |
| **Console** | every line starts with the board tag | `[F411] req=4901 resp=4901` |

The codes live in one header, `scripts/hw/firmware/board_id.h`, and `whois.py`
prints the identity for every serial port and for the gateway.

### Adding a board

1. Take the next free code (0x05..0x07 are free) and add it to `board_id.h`.
2. After the map is filled, `hr[0] = boardId(MODBUS_BOARD_<BOARD>);`
3. Print `BOARD_TAG` before every console line.
4. Never let a tool overwrite HR0; the batteries leave it alone and report it.

A bench run that cannot say which board answered is not a measurement.

## Which board answered

Two boards used to look identical (the WROOM and the F411 both start their map at
0x1000), which cost hours.  Every bench firmware now publishes its identity:

| HR0 | Board | Console tag |
|---|---|---|
| `0xB001` | Arduino Nano | `[NANO]`, `[NANO-HW]` |
| `0xB002` | ESP32-WROOM | `[WROOM]` |
| `0xB003` | ESP32-S3 | `[S3-GW]` |
| `0xB004` | STM32F411 | `[F411]` |
| `0xB008` | any `*_maxregs` sketch | `[MAXREGS]` |

```bash
python3 scripts/hw/whois.py --tcp 192.168.1.23
```

prints, for every serial port and for the gateway, which board answered.

## Writing and reading the boards

| Board | How to flash | Note |
|---|---|---|
| Nano | USB, `avrdude` through PlatformIO | reconnect the adapter after flashing |
| WROOM / S3 | USB | the S3 gateway also answers `s` on its console with its counters |
| F411 | **DFU**: BOOT0 + NRST, then `pio run -t upload` | the board must be plugged **straight into the PC**; the hub port drops it with `error -71` |

Reproducing a battery:

```bash
bash scripts/hw/set_clock.sh                  # only for the TLS sketch
cd scripts/hw/firmware/<board> && ~/.platformio/penv/bin/pio run -t upload
python3 scripts/hw/whois.py --tcp 192.168.1.23
python3 scripts/hw/battery_rtu_slave.py /dev/ttyUSB1 --board wroom --parity even
WROOM_PORT=/dev/ttyUSB1 bash audits/hw/run_bench.sh
```

## Traps that cost time on this bench

- **Adapters move.**  Map them with `whois.py` before believing a failure; a
  gateway answering `0x0B` after 500 ms is a disconnected RTU side, not a bug.
- **A stale firmware build looks like a broken link.**  One gateway was flashed
  with a mix of build flags; rebuilding with `rm -rf .pio/build/<env>` turned a
  25 % loss into 0 in 4781 requests.
- **The Nano needs time after a reset.**  Polling 0.5 s after reset answers 5 of
  6; polling 5 s answers 6 of 6.
- **The Nano's USB is the Modbus line** when `nano_slave_hw` runs: no console.
- **Inbound TLS needs a firewall rule** on the PC (`ufw` drops incoming by
  default) and the port must be above 1024 unless run as root.
- **Two masters on one pair corrupt frames.**  Do not poll an RS-485 bus from an
  adapter while the gateway is also driving it.

## What is not on the bench

An ESP8266, an Ethernet shield, a classic MAX485 with DE, a long RS-485 run, and a
TLS server on a board.  Rows 8-12 of `docs/TEST_MATRIX.md` need them.

### Two slaves on one bus: mixed parity is a bench observation, not a supported setup

Measured 2026-12-08 with two Nanos on one A/B pair:

| Board | Unit | Parity | HR0 | Battery |
|---|---|---|---|---|
| Nano 1, MAX485 with manual DE/RE | 1 | 8N1 | 0xB001 | **51/51**, soak 200/200 |
| Nano 2, auto-direction on the hardware UART | 2 | 8E1 | 0xB005 | **51/51**, soak 200/200 |

Both answered while sharing one pair of wires, **but that is not a configuration to
copy**.  A serial bus expects every device on it to use the same line settings, and this
bench run only worked because of a property of the AVR software UART:

> SoftwareSerial does not check parity and does not check the stop bit.  It reads the
> eight data bits, which are identical in 8N1 and 8E1, and hands them up.  So the 8N1
> slave processes the whole 8E1 stream as if it were its own, CRC included.

The proof is in the same measurement: a request sent at 8E1 to unit 1, which is 8N1,
**came back** — as a frame the master could not read.  It should have been silence.  What
kept the two boards apart was the unit number, not the parity.

The honest summary is therefore the opposite of an earlier note here: mixed parity is
not supported.  What the bench shows is that an 8N1 SoftwareSerial slave will quietly
take part in 8E1 traffic, which is a reason to be careful, not a feature.  A gateway
makes the point by itself: it speaks one parity on the bus, and
`local/bench-results/20261208-s3-cliente-gateway/` records the 8N1 slave answering
`0x0B` through it.

Use one parity for the whole bus.

### Reading the counters without a console

On these boards the USB console dies as soon as the RS-485 side is busy, so both
bench slaves mirror their counters into holding registers.  One poll of HR16..HR23
is the whole monitor, over the same bus, from any master:

| Register | Value |
|---|---|
| HR16 + HR17 | `rxBytes`, low then high half (32 bit) |
| HR18 | `rxFrames` |
| HR19 | `crcErrors` |
| HR20 | `framingErrors` |
| HR21 | `requests` served |
| HR22 | `responses` sent |
| HR23 | `overrunErrors` |

HR0 stays the board identity and HR1 onwards stays the map the batteries expect.

### A Nano on the hardware UART cannot receive while the USB is plugged in

The Nano's USB bridge is wired to D0/D1, the same pins the hardware UART uses.  Put
an RS-485 module on those pins and two drivers end up on D0: the module's `RO` and
the CH340's `TX`.  The CH340 wins, so the MCU never sees what arrives on the bus.

Measured on an auto-direction module at 9600 8E1, 2026-12-08:

| Direction | Result |
|---|---|
| TX, MCU to bus: 2238 bytes in 20 s | **perfect**: 373 clean `UNA2\r\n` runs, 0 stray bytes |
| RX, bus to MCU | **nothing**: the slave never hears a request |

So a Nano on the hardware UART works as a *transmitter* with USB attached, and as
a *slave* only when it is powered without USB (external 5 V on VIN/5V).  Keeping
the USB attached means dropping to `SoftwareSerial`, which is 8N1 and cannot share
a bus with 8E1 devices.

Flashing also needs the module off D0/D1 for the same reason.

### The three bench slaves, and what each one proves

Measured 2026-12-08, every battery a soak of 200 requests through the same USB-RS485
adapter (`auditor_battery.py`):

| Unit | Board | Parity | HR0 | Adapter | Battery |
|---|---|---|---|---|---|
| 1 | Arduino Nano (LGT8F328P clone) | 8N1 | `0xB001` | MAX485 with manual DE/RE | **51/51** |
| 2 | Arduino Nano (LGT8F328P clone) | 8E1 | `0xB005` | auto-direction | **51/51** |
| 3 | ESP8266EX | 8E1 | `0xB006` | auto-direction | **51/51** |

Three architectures (AVR, AVR again with a different UART path, Xtensa) and two
adapter styles, all passing the same battery, each identifying itself in HR0 so a
capture never leaves a doubt about who answered.

Units 1 and 2 were later confirmed sharing one pair of wires with different
parities, each answering only its own unit.

### Modbus TCP on the ESP8266, and updates over the air

`scripts/hw/firmware/esp8266_tcp_ota`: Modbus TCP on 502, HTTP update endpoint on
`:80/update`, identity `HR0 = 0xB006`, and the same counters at HR16..HR23 as the RTU
boards.  Measured 2026-12-08, ip 192.168.1.31:

| Check | Result |
|---|---|
| 100 requests on one connection | **100/100** |
| Latency, Nagle on | median 50.1 ms, p95 60.5 ms |
| Latency, after `setNoDelay` | **median 5.4 ms**, p95 9.7 ms |

The 50 ms was Nagle holding the small response until the previous segment was
acknowledged, with the peer delaying that ACK.  The library now turns Nagle off on an
accepted connection when the client type has `setNoDelay()`, detected at compile time
so the host tests and clients without it are unaffected.

#### Updating over the air

`espota` does not work behind a default-drop firewall: it asks the board to call back
to a port on the PC, and that call is blocked, so the tool reports "No response from
device" while the board is fine.  An HTTP endpoint inverts the direction:

```bash
curl -F "firmware=@.pio/build/esp8266tcp/firmware.bin" http://<ip>/update
```

`-F` (multipart) is required; `--data-binary` makes the server buffer the whole body
as a form and fails.  Verified by moving a marker register: HR1 went 0x9001 to 0x9101
after the upload.

This matters most for boards whose RS-485 module sits on RX0/TX0: flashing over USB
means unplugging the module every time, and over the air it stays where it is.
