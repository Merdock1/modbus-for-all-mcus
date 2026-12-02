# Status — 5.0.0-beta.1 core candidate (no critical/high open)

Scope of the completed core: **RTU, ASCII and TCP** server/client, gateway and
aggregator, from ATmega328P (Nano/Uno) to ESP32.  TLS is present as an
experimental `Port` and is not part of the production-ready core.

## Evidence

| Check | Result |
|---|---|
| Host tests | **68** (54 core/services + 14 transport), ASan/UBSan |
| Example builds | **19/19** (Nano, Uno, Blue Pill, ESP32, ESP8266) |
| AVR budget | RTU server 1144 B / 273 B; RTU client 1470 B / 39 B; ASCII server 908 B; ASCII client 1234 B |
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
2. Extraction of the X.509 role extension and binding it to `peer` is pending;
   `Server::onAuthorize` is available for an application policy.
3. Hardware-in-the-loop tests (RS-485, Ethernet, WiFi) are not automated.
4. Some N/M observations remain (stale RTU response edge cases, blocking sends).
5. ASCII examples configure 7E1; verify the remote equipment uses the same
   frame format.

Do not call TLS "MODBUS/TCP Security" in production until `docs/TLS.md` test
plan passes on the target board.
