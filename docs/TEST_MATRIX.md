# Test matrix

The order follows the combinations that matter for a real installation:
local transport first, then gateways, then TLS.

| # | Combination | What is tested | Status |
|---|---|---|---|
| 1 | **RTU -> RTU** | `RtuPort` bytes + CRC + t3.5, Client + Server | done |
| 2 | **TCP -> TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, split header | done |
| 3 | **RTU -> TCP** | Gateway maps RTU unit to TCP unit, forwards PDU, returns response to the RTU master | done at frame level |
| 4 | **TCP -> RTU** | Reverse gateway: TCP request to RTU client, response with original TCP transaction id | done at frame level |
| 5 | **RTU bytes** | good/bad CRC, t3.5, 256/257-byte limit; noise and broadcast still pending | partial |
| 6a | **ASCII** | client/server bytes, LRC, bad LRC ignored, delimiter change | done |
| 6 | **TCP bytes** | MBAP, split header, partial-PDU timeout; split PDU and disconnect pending | partial |
| 7 | **TLS -> TLS** | TLS port MBAP/transaction host test; real handshake pending | partial |
| 8 | **RTU -> TLS** | Gateway RTU server to TLS client | port exists; gateway test pending |
| 9 | **TLS -> RTU** | Gateway TLS server to RTU client | ESP8266 only; test pending |
| 10 | **TCP -> TLS** | Gateway TCP server to TLS client | port exists; test pending |
| 11 | **TLS -> TCP** | Gateway TLS server to TCP client | ESP8266 only; test pending |
| 12 | **Mixed concurrent** | Two gateways (RTU<->TCP and RTU<->TLS) and an aggregator sharing a bank | pending |
| 13 | **External TCP** | POSIX server + independent Python client (raw; pymodbus verified locally) | done |

CONF §9 checks (Unit ID 255, first/last address, max block, overflow),
FC03/FC10/FC17 boundaries and a 5k-frame PDU fuzz test are in `test/test_core`.
RTU framing has a 5k random-stream fuzz test in `test/test_rtu`.

Application-security tests in `test/test_core`: read-only blocks and global
lock (FC05/06/0F/10), validator mapping to 03/06, atomic multi-register
rejection, `PeerInfo` authorization, blocked `begin()`, FC11 field order and
capacity, stable FC2B conformity with an oversized object, FC14/15 file/record
validation, callback suppression on send failure and per-request timeout.

Rows 1-4 are host tests in `test/test_core/test_core.cpp`; rows 1-2 also have
byte-level tests in `test/test_rtu` and `test/test_tcp`. Rows 7-11 need the
generic `TlsPort`.

## Byte-level tests to add next

- RTU: good CRC, bad CRC, 1-byte noise, 4-byte minimum, 256-byte maximum,
  truncated frame, wrong slave, broadcast (no answer), t3.5 gap.
- TCP: split MBAP header, split PDU, length 0/1, length > 254, wrong protocol
  id, two transactions on one connection, disconnect mid-frame.
- TLS: handshake failure, certificate mismatch, closed connection, partial
  record.

These are transport tests, not service tests; they belong in
`test/test_transport` with a fake stream/socket pair.
