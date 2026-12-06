# Test matrix

The order follows the combinations that matter for a real installation:
local transport first, then gateways, then TLS.

Status legend: **done** = covered by host tests *and* measured on a board;
**host** = covered by host tests only; **partial**; **pending**.

| # | Combination | What is tested | Status |
|---|---|---|---|
| 1 | **RTU -> RTU** | `RtuPort` bytes + CRC + t3.5, Client + Server | **done, on hardware**: ESP32-S3 client to STM32F411 server, 1000 of 1000 requests in 60 s |
| 2 | **TCP -> TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, split header | server on hardware; **`TcpClientPort` host only** (only the TLS client ran on a board) |
| 3 | **RTU -> TCP** | Gateway maps RTU unit to TCP unit, forwards PDU, returns response | **host only**: no such gateway firmware exists in `scripts/hw/firmware/` |
| 4 | **TCP -> RTU** | Reverse gateway: TCP request to RTU client, response with original TCP transaction id | **done, on hardware** |
| 5 | **RTU bytes** | good/bad CRC, t3.5, 256/257-byte limit, noise, broadcast | **done, on hardware** |
| 6a | **ASCII** | client/server bytes, LRC, bad LRC ignored, delimiter change | host |
| 6 | **TCP bytes** | MBAP, split header, partial-PDU timeout, malformed headers, several clients | **partial**: this is exactly what failed as B-2; the split-frame check passes 30/30 after A9-2 |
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

Every bench firmware publishes its identity so a log says which board answered;
`scripts/hw/whois.py` prints it per port.  The batteries, the measurements and
the traps found are in `scripts/hw/README.md`.

## Still not measured in hardware

- a manual DE pin with a classic MAX485 (the bench uses auto-direction XY-K485);
- two slaves on one bus;
- ASCII on a board;
- the easy layer and `PollTable` in a sketch;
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
