# Hardware test batteries

Scripts that drive a real board over an adapter.  They are not part of the CI:
each needs a board flashed with the matching test sketch and a serial adapter
wired to its Modbus UART.  Kept here so the measurements in `docs/` can be
reproduced.

## Files

| File | What it is |
|---|---|
| `modbus_rtu.py` | Modbus RTU client over pyserial (FC01-06, 0F, 10, 16, 17, 18, 22, 23, broadcast) |
| `battery_rtu_slave.py` | The full slave battery: every function, exceptions, silence cases, throughput |
| `battery_speed.py` | RTT and validity sweep across baud rates against a slave with a console command to change speed |
| `battery_gateway.py` | End-to-end Modbus/TCP to RTU gateway check |
| `battery_slave_via_gateway.py` | The full function set on a slave reached through a gateway |
| `firmware/` | The sketches each battery needs, with their `platformio.ini` (H-2) |

## Firmware

`scripts/hw/firmware/` holds the four sketches the batteries expect, each with
its own `platformio.ini`:

| Folder | Board | Map |
|---|---|---|
| `nano_slave` | Arduino Nano, SoftwareSerial D2/D3 (8N1) | 8 HR at 0x3000, 4 IR at 0x4000, 8 coils, 4 DI |
| `wroom_slave` | ESP32-WROOM, UART1 GPIO16/17 (8E1) | 16 HR at 0x1000, 8 IR at 0x2000, 16 coils, 8 DI; `B<baud>` on the console changes the rate |
| `f411_slave` | STM32F411, Serial2 A2/A3 (8E1) | same as the WROOM |
| `s3_gateway` | ESP32-S3, TCP 502 to RTU UART1 | needs `WIFI_SSID` and `WIFI_PASS` in the environment |
| `wroom_tls_client` | ESP32-WROOM, Modbus/TCP over TLS client with mutual auth | talks to `tls_server.py` on the PC |

### TLS on the bench

`gen_certs.sh` creates a test CA and the server and client certificates, and
rewrites `firmware/wroom_tls_client/src/certs.h`.  The private keys stay out of
the repository.

```bash
bash scripts/hw/gen_certs.sh build/tls      # CA + server + client, and certs.h
cd build/tls && python3 ../../scripts/hw/tls_server.py 1802   # server on the PC
# flash firmware/wroom_tls_client, then watch its console
```

The server needs an inbound firewall rule for the port; on this machine `ufw`
drops incoming traffic by default, so add one for the port you use.

Status: the PC server works (TLS 1.3, client certificate validated by the CA,
Modbus answers over TLS).  The ESP32 client still rejects the server certificate
with mbedTLS `-9984`; the handshake fails in about 100 ms, before the client
sends its own certificate.

## Idempotent batteries

`battery_rtu_slave.py` saves the slave map first, puts a known state, checks the
echo of every write and restores what it found at the end, so it can run twice
with the same result.  Pass `--board` and `--parity` for the board under test.

## Requirements

```bash
pip install pyserial
```

## Usage

```bash
# A board flashed as an RTU slave (unit 1) on /dev/ttyUSB1, 9600 8E1
python3 scripts/hw/battery_rtu_slave.py /dev/ttyUSB1 --board wroom

# The same board on a SoftwareSerial port (8N1 only)
python3 scripts/hw/battery_rtu_slave.py /dev/ttyUSB3 --board nano --parity none

# Speed sweep; the slave sketch reads "B<baud>" on its console
python3 scripts/hw/battery_speed.py /dev/ttyUSB2 /dev/ttyUSB1

# Gateway reachable at a given IP, with a slave behind its UART
python3 scripts/hw/battery_gateway.py 192.168.1.23
```

## Results on 2026-12-05

| Board | Role | Battery | Result |
|---|---|---|---|
| ESP32-S3 + STM32F411 | gateway TCP<->RTU | gateway | 6/6, 50/50 in a row |
| STM32F411 (via the S3 gateway) | full register map | functions | 12/12 |
| ESP32-WROOM | RTU slave | functions | 17/17 (FC22, FC23, broadcast) |
| ESP32-WROOM | TCP server | TCP | 9/9 (unit 0xFF, transaction id) |
| Arduino Nano | RTU slave on D2/D3 (8N1) | functions | 17/17 |
| ESP32-WROOM | RTU slave | speed 1200..115200 | 200/200 at every rate |

Functions exercised on hardware for the first time by these batteries: FC22
(mask write), FC23 (read/write multiple), broadcast writes (unit 0), unit 0xFF
on TCP, and the TCP-to-RTU gateway.

## Largest single request per board

Firmware in `firmware/*_maxregs/` publishes a full block so one FC03 can fill the
protocol limit.  Frame length includes the unit, the PDU and the two CRC bytes.

| Board | Holding block | Largest FC03 answered | Frame | Coils (FC01) |
|---|---|---|---|---|
| ESP32-WROOM, 9600 8E1 | 125 regs | **125 (protocol maximum)** | 255 B | **2000 (maximum)**, 255 B |
| ESP32-S3, RS-485 9600 8E1 | 125 regs | **125 (protocol maximum)** | 255 B | **2000**, 255 B |
| STM32F411, RS-485 9600 8E1 | 125 regs | **125 (protocol maximum)** | 255 B | **2000**, 255 B |
| Arduino Nano, SoftwareSerial 8N1 | 60 regs | 60 (whole block) | 125 B | 16 (whole block) |

- Over the limit every board answers exactly exception 03: 126 registers gives
  `83 03`, and a count past the block gives exception 02.  No board truncates
  silently.
- The Nano cannot reach 125: two 125-register areas plus 2000 coils need 5.3 KB
  and it has 2 KB of RAM (`RAM 260.4%`, the sketch does not fit).  With 60
  registers it uses 1106 B of 2048 and answers 125-byte frames.
- Timing at 9600: 125 registers take 308 ms on both the F411 and the S3 (255
  bytes at 11 bits/byte is 292 ms of line time), so the packet size, not the
  board, sets the pace.
- The three boards with enough RAM reach the same ceiling, which is the point:
  the limit is the Modbus specification, not the library or the MCU.

## B-2: open, and not a slot-exhaustion limit after all

The auditor battery fails `frame sent in two parts 200 ms apart is answered`
with ConnectionResetError, in 2 or 3 of every 6 runs, in step 10 or step 40 but
never both.  The failure is purely random.  What was measured:

| Experiment | Result |
|---|---|
| Same request isolated, 100 tries, split at 1, 2, 4, 6, 7 and 9 bytes | 0 failures |
| Exact replica of the battery sequence, 20 rounds | 0 failures |
| Bursts of 6 connections plus the split frame, 20 rounds | 0 failures |
| `MODBUS_MAX_TCP_CLIENTS` = 4 / 8 / 16 | **2/6, 1/3, 1/3 failures**: the limit does not matter |
| Draining the listen backlog instead of returning early | 3/6: no better than the original 2/6, reverted |

Gateway counters around a failing run (`s` on the console):

```
before : TCP rxB=5598 rxF=437 proto=2 frame=0 crc=0 over=0 to=1
after  : TCP rxB=11214 rxF=873 proto=4 frame=0 crc=0 over=0 to=2
```

`frame=0` and `crc=0` say no frame was ever malformed, and `over=0` says no
connection was refused for lack of a slot.  The counters of a failing run and a
passing one are indistinguishable, so **the reset happens before the bytes reach
the library**: it is the ESP32 network stack dropping the socket, not the MBAP
state machine.

An earlier note in this file blamed slot exhaustion.  That was wrong: raising the
slot count from 4 to 16 did not change the failure rate.

Open.  What would settle it: a packet capture on the ESP32, or building the same
gateway on ESP8266 to see whether the reset follows the platform.

## Traps found on the bench

- **Start the TCP server after WiFi is connected.** Calling `Gateway::begin()`
  (or `TcpServerPort::begin()`) before the network stack is up makes ESP32
  abort in a reboot loop: `assert failed: tcpip_send_msg_wait_sem ...`.
- **`SoftwareSerial` is 8N1 only.** A battery run at 8E1 against a Nano on
  D2/D3 returns corrupted bytes; use `--parity none` there.
- **Reset the slave between runs.** A board that keeps running retains the
  values written by the previous battery, so an "idle" expectation fails.
