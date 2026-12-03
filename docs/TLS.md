# TLS / MODBUS/TCP Security — design

Status: **client on ESP32/ESP8266 and server on ESP8266 implemented; ESP32
server pending; X.509 role extraction and OpenSSL peer tests pending**.  The
document remains the design gate for the remaining server work and maps every
MUST of the MODBUS/TCP Security specification (SEC) to a platform and a test.

## Scope

TLS is a `Port`, not a change to the PDU layer.  It carries the same MBAP ADU
over a TLS 1.2+ record stream.  The default port is **802**; plain TCP keeps
502.

## Security requirements (SEC)

| ID | Requirement | Design decision |
|---|---|---|
| R-01/32/34/35 | TLS >= 1.2; no TLS 1.0/1.1/SSL | pin minimum version; reject older |
| R-02/03/06/07/08/10/41/44 | mutual X.509v3 authentication | server requests and validates a client certificate; reject if absent |
| R-14/39/61/62 | ECDHE-RSA-AES128-GCM-SHA256 or ECDHE-ECDSA-AES128-GCM-SHA256 | whitelist only these suites initially |
| R-37/50/51/54 | no NULL, MD5, SHA-1 | compile-time disabled list |
| R-46/52/55/59 | SHA-256 PRF/MAC, full chain, no compression | stack configuration |
| R-57/58/60 | max fragment length 512, renegotiation indication | negotiate/limit where the stack exposes it |
| R-16…R-31 | optional role extension OID `1.3.6.1.4.1.50316.802.1` | parse peer certificate; role -> permission table is application-owned |
| R-05 | MBAP unchanged inside TLS | `TlsPort` wraps bytes only |
| R-65 | unauthorized role -> exception 01 | `Server` authorization hook before `Pdu::process` |

## API

```cpp
template <class CLIENT>
class TlsClientPort : public Port {
    bool connect(const char* host, uint16_t port = 802);
    bool connect(IPAddress ip, uint16_t port = 802);
    CLIENT& client();              // CA/certificate/key provisioning
    bool usesTransactionIds() const override { return true; }
};
```

The client exists as `modbus::TlsClient` on ESP32 (`WiFiClientSecure`) and
ESP8266 (`BearSSL::WiFiClientSecure`).  `modbus::TlsServer` exists on ESP8266
as `TcpServerPort<BearSSL::WiFiServerSecure, BearSSL::WiFiClientSecure, true>`; the
application configures the server certificate, private key and client CA
through `server()`.  ESP32 has no secure server in its Arduino core, so it is
not exposed there.

`Server` has three authorization hooks (the full-range one takes precedence):

```cpp
bool onAuthorize(void* ctx, uint32_t peer, uint8_t function, uint16_t address);
bool onAuthorizePeer(void* ctx, const PeerInfo& peer, uint8_t function, uint16_t address);
bool onAuthorizeRequest(void* ctx, const PeerInfo& peer, const AuthRequest& request);
```

If either hook returns false, `Server` answers exception 01 before
`Pdu::process`.  The default policy is allow-all unless the application installs
a table.  `PeerInfo` carries the IPv4 text, remote port, connection slot, TLS
flag and an application role.  `TlsClientPort::setRole()` lets a sketch record a
role after it validates the certificate.  A TLS server can inspect the accepted
client in `onAccept()` and call `setPeerRole(slot, role)` before the first
request is served:

```cpp
tlsServer.onAccept(validateClient, &app);
// validateClient(ctx, slot, client) -> tlsServer.setPeerRole(slot, role)
```

The X.509 role-extension parser itself is still pending; the hook only
guarantees that the application can bind its own decision to the connection.

## Platform matrix

| Platform | Stack | Client | Server mTLS | Notes |
|---|---|---|---|---|
| ESP32 | mbedTLS / WiFiClientSecure | yes | needs certificate-required handshake; may need raw mbedTLS | primary target |
| ESP8266 | BearSSL | yes | BearSSL server possible, memory tight | test |
| STM32 + Ethernet | mbedTLS or wolfSSL | depends | depends | L4 level, document |
| RP2040/Pico W | mbedTLS/altcp | yes | depends | L4 |
| AVR Nano/Uno | none | **no** | **no** | physical RAM limit; TLS not supported on 8-bit AVR |
| Mega 2560 | none practical | no | no | same |

TLS is therefore a **level-X** feature; RTU/ASCII remain the 8-bit path.

## Certificate provisioning

- certificates and keys are provisioned by the application, never hard-coded in
  examples or the repository;
- store in NVS/flash with access control; no private key in Git;
- validate time with NTP/RTC before handshake; fail closed if the clock is not
  valid;
- support a development profile with a local CA and explicit `setInsecure()`
  **only** in a separate example, never as default.

## Test plan

1. OpenSSL `s_server`/`s_client` with a local CA, mTLS, TLS 1.2 and TLS 1.3
   rejected/accepted according to the matrix.  (A host MBAP-over-TLS-port unit
   test exists; it does not replace the handshake test.)
2. Wrong client certificate -> handshake failure, no PDU processed.
3. Missing client certificate -> handshake failure.
4. Role A may read, role B may write, role C denied -> exception 01.
5. Fragment size 512 and record fragmentation don't change MBAP behavior.
6. Gateway RTU<->TLS and TLS<->TCP using the same `Gateway`.
7. Memory/flash budget per platform documented before enabling by default.

## Open decisions

- D-3 (role authorization): approved? default deny.
- D-4 (NULL-SHA256 authentication-only suite): include disabled by default.
- Which Level-X boards are officially tested in CI (D-6).
- Certificate storage format per platform.

The client is experimental after compiling on ESP32/ESP8266.  The server is
experimental after compiling on ESP8266; the OpenSSL peer test and the
role-authorization policy are still required before calling it production-ready.
