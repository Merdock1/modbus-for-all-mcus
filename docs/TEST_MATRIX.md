# Test matrix

The order follows the combinations that matter for a real installation:
local transport first, then gateways, then TLS.

Status legend: **done** = covered by host tests *and* measured on a board;
**host** = covered by host tests only; **partial**; **pending**.

| # | Combination | What is tested | Status |
|---|---|---|---|
| 1 | **RTU -> RTU** | `RtuPort` bytes + CRC + t3.5, Client + Server | **done, on hardware**: ESP32-S3 client to STM32F411 server, 1000 of 1000 requests in 60 s |
| 2 | **TCP -> TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, split header | **done, on hardware**: ESP32-S3 client to the ESP8266 gateway; server side measured with **4 concurrent sockets**, 45/45 |
| 3 | **RTU -> TCP** | Gateway maps RTU unit to TCP unit, forwards PDU, returns response | **host only**: no such gateway firmware exists on the bench |
| 4 | **TCP -> RTU** | Reverse gateway: TCP request to RTU client, response with original TCP transaction id | **done, on hardware** |
| 5 | **RTU bytes** | good/bad CRC, t3.5, 256/257-byte limit, noise, broadcast | **done, on hardware** |
| 6a | **ASCII** | client/server bytes, LRC, bad LRC ignored, delimiter change | **done, on hardware** (2026-12-12): STM32F411 and ESP32-S3 at 9600 7E1, and, as a compatibility test outside Serial Line 2.5.2 (which asks for 7 data bits), a Nano on SoftwareSerial at 9600 8N1 (it cannot do 7E1; the PC side opened 8N1 for it), 12 of 12 cases each (read, write, an exception, a bad LRC and an unfinished frame that must get no answer, 125 registers); then 200 of 200 requests at 9600, 19200, 38400, 57600 and 115200 on the F411 and the S3 |
| 6 | **TCP bytes** | MBAP, split header, partial-PDU timeout, malformed headers, several clients | **done, on hardware**: split header after A9-2, and 1/2/3/4 simultaneous sockets on an ESP32-CAM, 45/45.  On an ESP32-S3 (2026-12-12): 300 connections that connect, ask once and leave, 300 of 300 answered with one and with four clients at a time, the server counting the same answers the clients received; a long connection right after a burst, 100 of 100; four clients with 500 requests each and a fifth one connecting, which takes the place of the oldest unused connection.  Before the `errno` fix the same burst lost 87 of 300 |
| 7 | **TLS -> TLS** | real handshake, mutual authentication, MBAP over TLS | **done, on hardware** (ESP32 client to a PC server; no TLS server on ESP32) |
| 8 | **RTU -> TLS** | Gateway RTU server to TLS client | pending |
| 9 | **TLS -> RTU** | Gateway TLS server to RTU client | ESP8266 only; pending |
| 10 | **TCP -> TLS** | Gateway TCP server to TLS client | pending |
| 11 | **TLS -> TCP** | Gateway TLS server to TCP client | ESP8266 only; pending |
| 12 | **Mixed concurrent** | Two gateways (RTU<->TCP and RTU<->TLS) and an aggregator sharing a bank | pending |
| 13 | **External TCP** | POSIX server + independent Python client | done |

## Hardware measured on 2026-12-05

Four boards, all identified by holding register 0 (`0xB0xx`) and a console tag:

| Board | Interface | Battery | Result |
|---|---|---|---|
| Arduino Nano | hardware UART D0/D1, 9600 **8E1** | auditor, 51 requirements + soak 300 | **51/51** |
| Arduino Nano | SoftwareSerial D2/D3, 9600 8N1 | editor, 20 checks | **20/20** |
| ESP32-WROOM | UART1 GPIO16/17, 9600 8E1 | auditor 50 requirements + soak 500 | **50/50** |
| ESP32-WROOM | Modbus/TCP server on WiFi | TCP battery, unit 0xFF, transaction ids | **9/9** |
| ESP32-S3 | gateway TCP:502 to RS-485 | auditor 36 requirements, 4 runs | **35-36/36** |
| STM32F411 | Serial2 A2/A3, 9600 8E1 | 12 functions through the gateway | **12/12** |
| All four | baud sweep 1200..115200 | 200 requests per rate | **200/200 each** |
| All four | largest single FC03 | protocol ceiling | **125 registers, 2000 coils** on WROOM, S3, F411; 60 on the Nano (2 KB RAM) |
| ESP32-WROOM | TLS client to a PC server, mutual auth | MBAP over TLS | **working**, 1311 ms handshake |
| ESP32-S3 gateway | 4781 requests under load | loss and errors | **0 lost**, `crc=0`, `frame=0` |

Every bench firmware publishes its identity so a log says which board answered, and a
script refused to accept a run where it could not.  That tooling is part of the bench and is
not published; the measurements and the traps it found are in `docs/BENCH.md`.

## Measured since then

- A manual DE pin with a classic MAX485 (DE and RE joined), a Nano on SoftwareSerial (guide A6).
- Five RTU slaves on one bus, plus a Mega 2560 on Serial1 (`docs/BENCH.md`).
- The easy layer in the RTU sketches of the guide (STM32F411 + ESP32-S3, Nano for A6, Mega 2560,
  RP2040 Zero) and `PollTable` in its TCP master (ESP32-S3 + ESP32-CAM).

## Still not measured in hardware


- TLS with a TLS *server* on a board (Arduino-ESP32 has no secure server socket);
- the gateway rows 8-12 above.

## Host-only coverage

CONF §9 checks (Unit ID 255, first/last address, max block, overflow),
FC03/FC10/FC17 boundaries and a 5k-frame PDU fuzz test are in `test/test_core`.
RTU framing has a 5k random-stream fuzz test in `test/test_rtu`.

Application-security tests in `test/test_core`: read-only blocks and global
lock (FC05/06/0F/10), validator mapping to 03/06, atomic multi-register
rejection, `PeerInfo` authorization, blocked `begin()`, FC11 field order and
capacity, stable FC2B conformity with an oversized object, FC14/15 file/record
validation, callback suppression on send failure and per-request timeout.

Rows 1-4 are host tests in `test/test_core/test_core.cpp`; rows 1-2 also have
byte-level tests in `test/test_rtu` and `test/test_tcp`.

## Measured on 2026-12-08

One RS-485 pair of wires shared by four slaves, plus WiFi nodes above them.

| Unit | Board | Transport | Identity | Battery |
|---|---|---|---|---|
| 1 | Arduino Nano (labelled LGT8F328P then; the chip is an ATmega328P, checked 2026-12-13) | SoftwareSerial, 9600 **8N1** | `0xB001` | **51/51**, 18/18 alternated |
| 2 | Arduino Nano | hardware UART, 9600 **8E1** | `0xB005` | **51/51**, 18/18 alternated |
| 3 | ESP8266 | (now the gateway, no longer a slave) | `0xB006` | 51/51 as a slave before the change |
| 4 | STM32F411 | USART2 A2/A3, 9600 8E1 | `0xB004` | **51/51**, 18/18 alternated |
| - | ESP8266 gateway | TCP :502 <-> RTU 9600 8E1 | - | 36 ms per read from the PC; unit 1 answers `0x0B` because the gateway speaks one parity and that slave is 8N1 |
| - | ESP32-S3 client | `TcpClientPort` over WiFi | `0xB003` | median 46 ms per transaction |
| - | ESP32-CAM | `TcpServerPort`, WiFi only | `0xB002` | 35/36, soak 200/200, up to 4 concurrent sockets |

Nagle, measured rather than assumed: `setNoDelay` took the server from a 50.1 ms median
to 5.4 ms (web GUI client) and the S3 client from about 312 ms to 46 ms.

Over the air: both ESP8266 and ESP32 serve HTTP updates on `:80/update`. `espota` is not
used — it needs a call back to a port on the PC and a default-drop firewall blocks it.

## Bilingual examples, measured on hardware (2026-12-10)

These are the examples added with the migration guide, not new protocol combinations.  Each
row says which board ran it and what was actually observed.

| Example | Board, link | What was measured |
|---|---|---|
| `SlaveReadWrite` (Spanish version) | ESP8266, RS-485 9600 8E1, unit 3 | **5/5**: two reads 1.6 s apart with the counter moving (44 -> 45), write and read back 600, `onWrite()` exactly once, coil read over FC01, digital input over FC02 |
| `SlaveReadWriteCore` (SoftwareSerial variant) | Nano (labelled LGT8F328P then; ATmega328P), 9600 **8N1**, unit 1, DE=D9 /RE=D10 | **5/5**, same five checks |
| `MasterReadWriteCore` (bench variant) | ESP32-S3 master on GPIO17/18, units 3 and 4 | **10 minutes**: 7198 frames, 1 with a bad CRC (caused by the PC probe), **0 status lines in failure**.  A held write line sent 16 frames in 8 s; a write line on request sent nothing until asked, then one frame per press |
| `TcpSlaveReadWrite` | ESP32-CAM over Wi-Fi, port 502 | **6/6** over TCP: reads, write and read back, `onWrite()`, coil, discrete input, plus throughput |
| `RtuToTcpBridge` | ESP32-S3, RS-485 on GPIO17/18 plus Wi-Fi | **RTU side only**: 64 frames in 8 s, 0 CRC errors, one read every 500 ms to each of two slaves.  The TCP side was not measured: the board stopped associating to the access point |

**Character format on one bus.** The Nano over SoftwareSerial runs **8N1** and every other
board runs **8E1**.  A master configured for one format cannot talk to both groups, which is
the finding A11-2 and is not fixed by the library: the tests above never had a master talking
to both formats on the same bus, and each evidence file says which format the master used with
each unit.
