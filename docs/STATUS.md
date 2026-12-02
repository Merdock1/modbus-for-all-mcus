# Status — 5.0.0-beta.2 core candidate (no critical/high open)

Scope of the completed core: **RTU, ASCII and TCP** server/client, gateway and
aggregator, from ATmega328P (Nano/Uno) to ESP32.  TLS is present as an
experimental `Port` and is not part of the production-ready core.

## Evidence

| Check | Result |
|---|---|
| Host tests | **79** (64 core/services + 15 transport), ASan/UBSan |
| Example builds | **19/19** scripted (Nano, Uno, Blue Pill, ESP32, ESP8266) |
| AVR budget | RTU server 664 B; RTU client 979 B; ASCII server 663 B; ASCII client 990 B |
| External interop | POSIX server + independent Python client; pymodbus 3.16 verified locally |
| CI | host + AVR budget + transport + strict compile + example matrix |

## Audit status (reports in audits/)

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
  `WriteValidator`; FC05/06/0F/10/16/17 reject with 03/04/06 before changing
  the bank (atomic).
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
  frame, Client keeps only a request frame.  Measured Nano: 664 B RTU server
  (was 1155), 979 B RTU client (was 1470).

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

## Known limits / not production-ready

1. **TLS handshake** against OpenSSL is not executed in CI; ESP32 TLS server is
   not implemented. `TlsPort` is experimental.
2. Extraction of the X.509 role extension and binding it to `PeerInfo::role` is
   pending; `onAuthorizePeer` is available for an application policy.
3. Hardware-in-the-loop tests (RS-485, Ethernet, WiFi) are not automated.
4. ESP-IDF native ports and RTOS lock hooks are not implemented; see
   `docs/PLATFORMS.md`.
5. ASCII examples configure 7E1; verify the remote equipment uses the same
   frame format.

Do not call TLS "MODBUS/TCP Security" in production until `docs/TLS.md` test
plan passes on the target board.
