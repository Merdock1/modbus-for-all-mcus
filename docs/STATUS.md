# Status — 5.0.0-beta.3

Scope of the completed core: **RTU, ASCII and TCP** server/client, gateway and
aggregator, from ATmega328P (Nano/Uno) to ESP32.  TLS is present as an
experimental `Port` and is not part of the production-ready core.

## Evidence

| Check | Result |
|---|---|
| Host tests | **205** reported (143 core/services + 62 transport), ASan/UBSan; 202 distinct, because 3 configuration tests run in both environments |
| Example builds | **175** builds in `scripts/build_examples.sh` (Uno, Nano, Mega 2560, Blue Pill, Black Pill, ESP32, ESP32-S3, ESP8266), run by CI |
| AVR budget | RTU server 666 B; RTU client 984 B; ASCII server 677 B; ASCII client 995 B |
| External interop | POSIX server + independent Python client; pymodbus 3.16 verified locally |
| CI | host + AVR budget + transport + strict compile + example matrix |
| **Hardware** | 2026-12-05: four boards, Nano, ESP32-WROOM, ESP32-S3, STM32F411 (`docs/TEST_MATRIX.md`, `docs/BENCH.md`); 2026-12-12: conformance cases on ESP32-S3 (TCP) and STM32F411 (RTU) (`docs/CONFORMANCE.md`) |
| RTU slave, measured | Nano 51/51 (8E1 on the hardware UART) and 20/20 (8N1); WROOM 50/50 with a 500-request soak |
| Gateway, measured | S3 to F411: 0 lost of 4781 requests, `crc=0`, `frame=0`; 35-36 of 36 requirements |
| Largest single FC03 | 125 registers and 2000 coils on WROOM, S3 and F411; 60 registers on the Nano (2 KB RAM) |
| TLS, measured | ESP32-WROOM client to a PC server, mutual authentication, MBAP over TLS working |

## Audit status

- **C1–C5**: fixed (FC2B loop, RTU 256-byte ADU, file/FC17 limits, stack/Frame
  copies).
- **A1–A11**: FC18 format, atomic FC10/17, gateway policy/queue, client
exceptions/echo/broadcast, TCP tokens, FC15/FC2B.  A9 was re-opened by the
  2026-12-01 re-audit; listen-only, event ordering, APP event bytes and the
  0x0B-0x12 counters are corrected (0x10/0x11 from NAK/busy results, 0x12 from
  port overruns).
- **M1/M2/M6/M7, N2/N8/N9/N10/N11**: fixed.
- **CONF §9**: first/last address, max block, overflow, Unit ID 255.
- Fuzzing smoke: 5k PDU frames + 5k RTU streams.

## Integral audit 2026-12-02 (5.0.0-beta.2)

- **T1**: `Server::onAuthorizePeer` receives `PeerInfo` (IPv4, remote port,
  connection slot, TLS flag, application role); TCP/TLS ports fill it.  X.509
  role extraction on the server remains pending.
- **T2/G1**: read-only blocks, global `setReadOnly()`, per-value
  `WriteValidator`; FC05/06/0F/10/16/17 reject before changing the bank
  (atomic): read-only/locked -> 02 (03 up to 5.0.0-beta.3), validator -> its
  own result.
- **T4**: a rejected `begin()` blocks `task()` until a successful begin.
- **T5**: FC2B reports one stable conformity byte; objects that cannot fit a
  PDU are skipped instead of creating an unreachable next page.
- **T6**: TLS examples sync the clock before the handshake.
- **T7**: README server example calls `server.begin()`.
- **M2/M3**: t1.5 intra-frame guard, t3.5 silence before DE/RE, flush of late
  serial answers.
- **M8/N3/N5/N6/N7**: FC11 capacity + run-indicator order, FC14/15 file/record
  validation, no callback on send failure, `setNextTimeout()`, capacity-aware
  `serverId()`.
- **O1/O2/O3**: RTU receives into the frame, Server no longer owns a request
  frame, Client keeps only a request frame.  Measured Nano at the time: 668 B RTU server
  (was 1155), 983 B RTU client (was 1470); the current figures are in the table above.

## Contrast audit 2026-12-02 (audit-5)

The external contrast report reproduced eleven defects on release `5.0.0-beta.2`.  All
block-A defects are fixed with regression tests:

- **MF-31**: `RtuPort::task()` no longer reads over an undelivered frame;
  `AsciiPort` has the same guard.  This was a regression introduced by O1.
- **MF-01**: IPv4 formatting uses `IPAddress::operator[]`; the host stub now
  matches the real little-endian union of the Arduino cores.
- **MF-02**: a partial TCP/TLS write closes the connection and increments
  `protocolErrors`; no resynchronization attempt.
- **MF-03**: Gateway broadcasts go through `Client::requestRaw()`, respect the
  100 ms turnaround/pending slot, reject broadcast reads and use the FIFO.
- **MF-09**: `onAuthorizeRequest` sees the full read/write range; legacy FC17
  hooks are called twice (read and write) and both must authorize.

Block B/C fixes: **MF-04** server blocked until `begin()`; **MF-05** overrun
counter is delta-accumulated; **MF-06** `RegisterBank::update()` lets the owner
refresh a read-only map while remote writes still answer 02 (03 up to 5.0.0-beta.3); **MF-07** FC15
validates every sub-request before writing; **MF-08** FC08 validates length,
restart data and the ASCII delimiter; **MF-10** TCP slots are round-robin;
**MF-11** `peer==0` no longer selects a client; **MF-12** multiregister wrap
and 32-bit `count()`; **MF-13** TX updates `lastByteUs_` and pending-frame
collision counts as overrun; **MF-15** CR only before the ASCII delimiter;
**MF-16** invalid arguments set `lastError()`; **MF-20** TLS reports the real
port; **MF-21** dead field removed.  MF-17/18/19 are documented contracts.

**onWrite (2026-12-03):** optional `Server::onWrite` notification after an
accepted FC05/06/0F/10/16/17 write, after the response.  Default on; compile it
out with `MODBUS_ENABLE_ON_WRITE=0` (zero RAM/flash).  Measured Uno cost: 4 B
RAM / 230 B flash.  New `RtuServerOnWrite` example.

**Verification observations (2026-12-03):** V-1 FC08 restart always records
event 00 (0000 preserves the old log, FF00 clears it first); V-2 Gateway
broadcast route/queue requirements documented; V-3 ASCII keeps the next complete
frame instead of draining it.

## Owner-ratified API changes (2026-12-03)

The owner ratified the four API changes proposed after audit-5:

1. `RegisterBank::update()` for owner-side refresh of a read-only map.
2. `Server::onAuthorizeRequest()` with the full read/write range (legacy FC17
   hooks keep the double invocation).
3. `RegisterBank::count()` returning `uint32_t`.
4. Immediate broadcast callback documented as the contract (no deferred
   callback; does not add a response path).

## Re-audit 2026-12-01

- **R1/R2**: ASCII PDU limit fixed; streaming decoder fits Nano (1053/1230 B).
- **R3**: FC08/03 changes the **end** delimiter (`CHAR 00`) and echoes correctly.
- **R4/R5**: listen-only suppresses all responses except processing FC08/01;
  event counter counts successful messages; event log is newest-first with APP
  receive/send bits.
- **R6**: 0B/0C/0E updated; 0x10/0x11 from NAK/busy results and 0x12 from
  port overruns.
- **R7/R8**: broadcast authorization is silent; broadcast turnaround and pending
  serial transaction checks enforced.
- **R9/M1/M5/R11**: hook exceptions 05/06/08/0A/0B; FC 0/≥0x80 silent; serial
  unit filtering; Busy when no pending slot.
- **R10**: transports compile with `-Werror` in CI.
- Examples: educational headers, USER SETTINGS, 7E1 ASCII, RAM notes.

## External audit "Gemini" 2026-12-03 (G7)

Every claim of the external report was reproduced with probes on 2026-12-03.  The probes
and the evaluation belong to the bench and are not published.

- **G7-1** `PollTable` rejects counts above the protocol limit and blocks that
  wrap the address space; the broadcast PDU is sized before writing (the
  stack-buffer-overflow is gone and the impossible line is refused at `add()`).
- **G7-2** FC2B read-device-id-all ends with `BadFrame` on a page that makes no
  progress; the timeout covers the whole identification.
- **G7-3** `Server::setUnit()` applies the serial rule of `begin()` (1..247)
  and returns `bool`; `setUnit(0)` no longer makes a serial server a wildcard.
- **G7-4** `Aggregator::addHolding()` rejects an address wrap.
- **G7-5** TCP accept is bounded per `task()`; a full table closes the
  oldest unused connection, as the Messaging Implementation Guide recommends;
  `setEvictIdleMs()` sets how long a connection must be silent to count as unused
  (MF-32, revised 2026-12-12).
- **G7-6** `PollTable` keeps its own clock (constructor argument); the shared
  static `setClock()` is gone.
- **G7-7/8/9** the "never blocks" claim is corrected for the serial case and the
  legacy `onAuthorize`/`onAuthorizePeer`/`serverId` hooks are documented as
  unsafe or obsolete (range policies: `onAuthorizeRequest`).
- **G7-10** gateway contexts sized by `MODBUS_GATEWAY_PENDING`.
- **E7-1/E7-2** ESP32 `begin(baud, config, rxPin, txPin)`; poll line 22 → 17 B
  on AVR (`EasyRtuMaster` on Uno 1099 → 1079 B, guarded by `static_assert`).

## R8-1 on hardware (2026-12-05)

The receiver used to time frame boundaries from the moment it read each byte, so
a `loop()` longer than 1.5 characters looked like a gap on the wire.  The host
probe showed 0 of 50 answers once the loop took 1 ms.

Confirmed on a board, not just in the probe: `f411_slave_slow` is the same slave
with `delay(2)` in `loop()`, behind the S3 gateway.  The auditor battery passes
**36 of 36**, 200 direct requests pass **200 of 200**, and the gateway reports
`RTU rxF=1333 frame=0 crc=0` on 2026-12-08.

## Known limits / not production-ready

1. **TLS handshake** against OpenSSL is not executed in CI; ESP32 TLS server is
   not implemented. `TlsPort` is experimental.
2. Extraction of the X.509 role extension and binding it to `PeerInfo::role` is
   pending; `onAuthorizePeer` is available for an application policy.
3. Hardware-in-the-loop tests are **not automated**: the bench tooling drives them, but a
   person runs them, and that tooling is not published.  What is measured and what is still
   untested is listed in `docs/TEST_MATRIX.md`; the wiring is in `docs/BENCH.md`.
4. ESP-IDF native ports and RTOS lock hooks are not implemented; see
   `docs/PLATFORMS.md`.
5. ASCII examples configure 7E1; verify the remote equipment uses the same
   frame format.
6. Roadmap: aggregator freshness/quality per slave (MF-24), gateway dangerous
   function filter (MF-25), TCP reconnect example (MF-26), native ESP-IDF/RTOS
   (MF-27), performance (MF-29/30).

Do not call TLS "MODBUS/TCP Security" in production until `docs/TLS.md` test
plan passes on the target board.
