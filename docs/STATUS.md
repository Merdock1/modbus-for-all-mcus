# Status — core release candidate

Scope of the completed core: **RTU, ASCII and TCP** server/client, gateway and
aggregator, from ATmega328P (Nano/Uno) to ESP32.  TLS is present as an
experimental `Port` and is not part of the production-ready core.

## Evidence

| Check | Result |
|---|---|
| Host tests | **59** (47 core/services + 12 transport), ASan/UBSan |
| Example builds | **19/19** (Nano, Uno, mega/Blue Pill, ESP32, ESP8266) |
| AVR budget | server 1350 B static / 273 B worst frame; client 1564 B / 39 B |
| External interop | POSIX server + independent Python client; pymodbus 3.16 verified locally |
| CI | host + AVR budget + transport + strict compile + example matrix |

## Audit closure (2026-11-30)

- **C1–C5**: fixed (FC2B loop, RTU 256-byte ADU, file/FC17 limits, stack/Frame
  copies).
- **A1–A11**: FC18 format, atomic FC10/17, gateway serial/TCP policy and queue,
  client exceptions/echo/broadcast, TCP connection tokens, FC08 state/counters,
  FC15 limit, FC2B pagination.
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
5. ASCII examples use the Arduino default frame format; configure 7E1/8N1 for
   the installation.

Do not call TLS "MODBUS/TCP Security" in production until `docs/TLS.md` test
plan passes on the target board.
