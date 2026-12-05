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
| `check_identities.sh` | Fails if a firmware does not name its board (see the policy in `firmware/board_id.h`) |
| `whois.py` | Prints which board answers on every serial port and on the gateway |
| `modbus_ascii.py` | Modbus ASCII master, with LRC |
| `gen_certs.sh`, `set_clock.sh`, `tls_server.py` | The TLS bench: CA and certificates, the build-time clock, the PC server |

## Firmware

`scripts/hw/firmware/` holds the four sketches the batteries expect, each with
its own `platformio.ini`:

| Folder | Board | Map |
|---|---|---|
| `nano_slave` | Arduino Nano, SoftwareSerial D2/D3 (8N1) | 8 HR at 0x3000, 4 IR at 0x4000, 8 coils, 4 DI |
| `nano_slave_hw` | Arduino Nano, **hardware UART D0/D1 at 9600 8E1** | same map; the USB console is the Modbus line while it runs |
| `wroom_slave` | ESP32-WROOM, UART1 GPIO16/17 (8E1) | 16 HR at 0x1000, 8 IR at 0x2000, 16 coils, 8 DI; `B<baud>` on the console changes the rate |
| `f411_slave` | STM32F411, Serial2 A2/A3 (8E1) | same as the WROOM |
| `s3_gateway` | ESP32-S3, TCP 502 to RTU UART1 | needs `WIFI_SSID` and `WIFI_PASS` in the environment |
| `wroom_tls_client` | ESP32-WROOM, Modbus/TCP over TLS client with mutual auth | talks to `tls_server.py` on the PC |

### TLS on the bench — working

`gen_certs.sh` creates a test CA plus the server and client certificates and
rewrites `firmware/wroom_tls_client/src/certs.h`.  Private keys stay in `local/`.

```bash
bash scripts/hw/gen_certs.sh local/certs
bash scripts/hw/set_clock.sh              # bake the PC clock into the sketch
cd local/certs && python3 ../../scripts/hw/tls_server.py 1802 &
# flash firmware/wroom_tls_client
```

Measured on 2026-12-05, ESP32-WROOM to the PC server:

```
TLS connect=1  handshake=1311 ms
TLS session up
result=0 HR0=0x1000 HR1=0x1001 ok=1 bad=0
```

and the server logged `client 192.168.1.22 authenticated, cert
CN=['modbus-client.local']`, so both directions validate.

Three things had to be right, and each one produced the same opaque `-9984`:

1. **The SAN must carry the server address as a DNS name, not as an IP.**
   mbedTLS in Arduino-ESP32 compares the hostname as a string and does not match
   `subjectAltName = IP:192.168.1.21`.  OpenSSL does match it, so the same
   certificate worked from the PC and failed from the board.  `gen_certs.sh`
   now emits `subjectAltName=DNS:192.168.1.21,...`.
2. **The board needs a plausible clock.** X.509 has a validity window and
   `settimeofday` from a build-time epoch is instant; NTP is only a refinement.
3. **The test server must not block in `accept()`.** The first server wrapped
   the socket inline, so one stalled handshake stopped every later connection
   and looked like the client hanging.

Also useful: the Arduino wrapper returns a generic error for a certificate
failure, so the reason has to be read from the TLS log.  Building with verbose
logging and printing `mbedtls_ssl_get_verify_result()` after the handshake shows
the flags (for the IP-SAN case it was `0x4`, `BADCERT_CN_MISMATCH`).

## The Nano on its hardware UART (8E1)

`nano_slave_hw` puts the slave on D0/D1, the UART shared with the USB bridge, at
9600 8E1, which is what a real installation uses.  The USB console is occupied by
the Modbus line, so `upload_port` is the Nano's own USB port and the bus is
`/dev/ttyUSB0` as well.

Two things to know, both measured:

- **The first requests after a reset are lost.** Waiting 0.5 s before polling
  gives 5/6; waiting 5 s gives 6/6.  The ATmega's receiver needs time to settle.
- Because of that, `audits/hw/auditor_battery.py` retries a register count once in
  `discover()` before calling it unsupported.  Without the retry a single lost
  frame made it report "0 holding registers" and stop.

With the fix the auditor battery on this board is **51/51**, against 20/20 for the
SoftwareSerial sketch (which is 8N1 only).

## Identify the wiring before trusting a result

Adapters move.  On 2026-12-05 the RS-485 cable came out of the S3 and an adapter
ended up on a different board, which made several bench steps fail for reasons
that had nothing to do with the library: a gateway answering `0x0B` after 512 ms
on every request, and a "register map" that did not match the firmware.  Both
were wiring, not code.

Before a run, ask each adapter who is behind it.  Every board answers with its
own map, which identifies it:

| Map on HR0.. | Board |
|---|---|
| `0x3000, 0x3001` | Arduino Nano (`nano_slave`), 8N1 |
| `0x1000, 0x1001` | ESP32-WROOM or STM32F411 (`*_slave`), 8E1 |
| 125 registers `0x1000+i` | the `*_maxregs` firmware is still flashed |

```bash
python3 scripts/hw/battery_rtu_slave.py /dev/ttyUSB3 --board nano --parity none
```

Two symptoms and what they mean:

- **A gateway answering `0x0B` (target failed) in about 500 ms for every
  request** means the RTU side is disconnected: the gateway cannot hear the
  slave.  Check the two wires and the ground before looking at the code.
- **A register map that does not match the firmware** usually means a previous
  battery left the board with the wrong sketch, for example `*_maxregs` still
  flashed after the register-ceiling test.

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

## B-2: open, and only reachable inside the bench runner

The auditor checks that a frame split into two TCP writes 200 ms apart is
answered.  It fails in step 10 and step 40 of `run_bench.sh` and nowhere else.

Measured with the four boards healthy (2026-12-05):

| Experiment | Result |
|---|---|
| 40 split frames on their own | 40/40 |
| The exact battery sequence (three malformed MBAP headers, `alive()` checks, then the split frame), 10 rounds | 10/10 |
| 300 requests of sustained load, then 20 split frames | 300/300 and 20/20 |
| `MODBUS_MAX_TCP_CLIENTS` at 4, 8 and 16 | 2/6, 1/3, 1/3 failures: the slot count is not the cause |
| Draining the listen backlog instead of returning early | 3/6 against 2/6 for the original, reverted |

Gateway counters during a full run:

```
TCP  rxB=30666 rxF=2385 proto=1 frame=0 crc=0 over=6 to=2
RTU  rxB=18337 rxF=2382 proto=0 frame=0 crc=0
```

`frame=0` and `crc=0` say no frame was ever malformed, and `over=0` in the runs
that fail says no connection was refused for lack of a slot, so a failing run and
a passing one show the same numbers.  The socket is closed before the bytes reach
the library.

Two earlier notes in this file were wrong and are corrected here:

1. It blamed slot exhaustion.  Raising the limit from 4 to 16 changes nothing.
2. Part of what the auditor saw was a **loose RS-485 cable**, which makes the
   gateway answer `0x0B` after the client timeout and connections pile up.  With
   the cable in place the gateway is 300/300 under sustained load.

What is left is small and start-up specific: it only shows when step 10 runs
right after the ESP32-S3 gateway boots, so the working theory is the socket being
reset while WiFi settles.  Not a defect of the MBAP state machine.  To settle it
a packet capture on the ESP32 is needed, or running the same gateway on an ESP8266
to see whether the reset follows the platform.

## Traps found on the bench

- **Start the TCP server after WiFi is connected.** Calling `Gateway::begin()`
  (or `TcpServerPort::begin()`) before the network stack is up makes ESP32
  abort in a reboot loop: `assert failed: tcpip_send_msg_wait_sem ...`.
- **`SoftwareSerial` is 8N1 only.** A battery run at 8E1 against a Nano on
  D2/D3 returns corrupted bytes; use `--parity none` there.
- **Reset the slave between runs.** A board that keeps running retains the
  values written by the previous battery, so an "idle" expectation fails.
