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

## B-2: the gateway resets a connection when its slots are exhausted

The auditor battery reports one failure, intermittently, and it moves between
runs: `frame sent in two parts 200 ms apart is answered` fails with
ConnectionResetError in step 10 in some runs and in step 40 in others, never in
both.  Isolated it never fails: 100 split frames with 100 ms of spacing, at
split points 1, 2, 4, 6, 7 and 9, alone and after malformed MBAP headers.

The gateway firmware now prints its counters when it receives `s` on the
console.  Read after a full bench run:

```
TCP  rxB=30666 rxF=2385 proto=1 frame=0 crc=0 over=6 to=2
RTU  rxB=18337 rxF=2382 proto=0 frame=0 crc=0
```

`frame=0` and `crc=0` rule out the MBAP state machine: no frame was ever
malformed.  `over=6` counts connections that arrived with every slot busy and
`to=2` a connection that was left half-open until it timed out.  The battery
opens and closes connections faster than the ESP32 frees the closed ones
(`WiFiServer` reports the close on a later `task()`), so the fourth slot runs
out and `TcpServerPort::accept()` closes the incoming connection.

So B-2 is a capacity limit, not a protocol defect: `MODBUS_MAX_TCP_CLIENTS` is 4
by default.  Options if a real installation reconnects that fast: raise the
limit, or make the bench wait between connections.

## Traps found on the bench

- **Start the TCP server after WiFi is connected.** Calling `Gateway::begin()`
  (or `TcpServerPort::begin()`) before the network stack is up makes ESP32
  abort in a reboot loop: `assert failed: tcpip_send_msg_wait_sem ...`.
- **`SoftwareSerial` is 8N1 only.** A battery run at 8E1 against a Nano on
  D2/D3 returns corrupted bytes; use `--parity none` there.
- **Reset the slave between runs.** A board that keeps running retains the
  values written by the previous battery, so an "idle" expectation fails.
