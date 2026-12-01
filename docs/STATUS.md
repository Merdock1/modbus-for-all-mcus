# Status — core candidate (audit not closed)

Scope of the completed core: **RTU, ASCII and TCP** server/client, gateway and
aggregator, from ATmega328P (Nano/Uno) to ESP32.  TLS is present as an
experimental `Port` and is not part of the production-ready core.

## Evidence

| Check | Result |
|---|---|
| Host tests | **65** (52 core/services + 13 transport), ASan/UBSan |
| Example builds | **19/19** (Nano, Uno, Blue Pill, ESP32, ESP8266) |
| AVR budget | RTU server 1364 B / 273 B; RTU client 1564 B / 39 B; ASCII server 1126 B; ASCII client 1328 B |
| External interop | POSIX server + independent Python client; pymodbus 3.16 verified locally |
| CI | host + AVR budget + transport + strict compile + example matrix |

## Audit closure (2026-11-30)

- **C1–C5**: fixed (FC2B loop, RTU 256-byte ADU, file/FC17 limits, stack/Frame
  copies).
- **A1–A11**: FC18 format, atomic FC10/17, gateway policy/queue, client
exceptions/echo/broadcast, TCP tokens, FC15/FC2B.  A9 was re-opened by the
  2026-12-01 re-audit; listen-only, event ordering and the 0C counter are
  corrected, but the full event-byte semantics and 10/11/12 counters remain
  partial.
- **M1/M2/M6/M7, N2/N8/N9/N10/N11**: fixed.
- **CONF §9**: first/last address, max block, overflow, Unit ID 255.
- Fuzzing smoke: 5k PDU frames + 5k RTU streams.

## Known limits / not production-ready

1. **TLS handshake** against OpenSSL is not executed in CI; ESP32 TLS server is
   not implemented. `TlsPort` is experimental.
2. Extraction of the X.509 role extension and binding it to `peer` is pending;
   `Server::onAuthorize` is available for an application policy.
3. Hardware-in-the-loop tests (RS-485, Ethernet, WiFi) are not automated.
4. Some N observations remain (stale RTU response edge cases, blocking sends).
5. ASCII examples configure 7E1; verify the remote equipment uses the same
   frame format.

Do not call TLS "MODBUS/TCP Security" in production until `docs/TLS.md` test
plan passes on the target board.
