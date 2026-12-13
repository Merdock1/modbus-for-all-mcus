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
| R-37/50/51/53/54 | no `TLS_NULL_WITH_NULL_NULL`; no HMAC-MD5, HMAC-SHA-1 or NULL HMAC; no SHA-1 in the PRF | compile-time disabled list |
| R-48/49 | a suite with encryption where encryption is required; NULL bulk encryption only where it is not | only the AES-GCM suites above are offered, so traffic is always encrypted; no NULL-bulk suite (R-49, R-66/67 not used) |
| R-46/52/55/59 | SHA-256 PRF/MAC, full chain, no compression | stack configuration |
| R-57/58/60 | max fragment length 512, renegotiation indication | negotiate/limit where the stack exposes it |
| R-16…R-30, R-65 | optional role extension OID `1.3.6.1.4.1.50316.802.1`, one role per certificate | parse peer certificate; role -> permission table is application-owned |
| R-05 | MBAP unchanged inside TLS | `TlsPort` wraps bytes only |
| R-31 | a request rejected by authorization -> exception 01 (Illegal Function) | `Server` authorization hook before `Pdu::process` |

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

### Making a local CA and the two certificates

For a bench of your own, generate the CA, the server and the client with `openssl`:

```bash
# 1) the CA
openssl req -x509 -newkey rsa:2048 -sha256 -days 3650 -nodes \
  -keyout ca.key -out ca.crt -subj "/CN=My Modbus Test CA" \
  -addext "basicConstraints=critical,CA:TRUE,pathlen:0" \
  -addext "keyUsage=critical,keyCertSign,cRLSign"

# 2) the server, with the address the board connects to in a DNS SAN
A=192.0.2.10            # the address of your server
openssl req -new -newkey rsa:2048 -sha256 -nodes \
  -keyout server.key -out server.csr -subj "/CN=$A"
printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\nsubjectAltName=DNS:%s,DNS:modbus-server.local,DNS:localhost\n' "$A" > server.ext
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -days 825 -sha256 -extfile server.ext -out server.crt

# 3) the client
openssl req -new -newkey rsa:2048 -sha256 -nodes \
  -keyout client.key -out client.csr -subj "/CN=modbus-client.local"
printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth,serverAuth\nsubjectAltName=DNS:modbus-client.local\n' > client.ext
openssl x509 -req -in client.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -days 825 -sha256 -extfile client.ext -out client.crt

# 4) check the chain before flashing anything
openssl verify -CAfile ca.crt server.crt client.crt
```

The PEM text goes into the sketch however your application provisions it.  The code
reference is `TlsClient` and `TlsServer` in `examples/`; both read the certificates from
`<Name>_CERT` macros that the sketch fills in.  `ca.key`, `server.key` and `client.key` stay
out of the repository: a private key in Git is a key you no longer control.

### Pitfalls measured on the bench (2026-12-05)

Every one of these fails with the same opaque `-9984` from the Arduino wrapper,
so they are worth knowing before debugging the library:

| Symptom | Cause | Fix |
|---|---|---|
| Handshake fails in ~100 ms, works from a PC with the same certificate | The server certificate carries `subjectAltName = IP:<addr>`.  mbedTLS in Arduino-ESP32 compares the hostname as a string and does not match IP-type SANs; OpenSSL does, so the PC accepts it | Put the address in a **DNS** SAN: `subjectAltName=DNS:<server-address>,DNS:modbus-server.local`.  mbedTLS then matches the text it was given |
| Same, after the SAN is fixed | The board has no plausible clock, so the validity window check fails | `settimeofday()` from an epoch baked in at build time before connecting, then NTP as a refinement |
| The client seems to hang in `connect()` | The server blocked in `accept()` on a stalled handshake | Give each connection its own thread and a socket timeout |

Getting the reason out of the wrapper takes one extra step, because it returns a
generic error: after the handshake, `mbedtls_ssl_get_verify_result()` gives the
flags, and `0x4` is `BADCERT_CN_MISMATCH`.  On 2026-12-05 the bench measured mutual
authentication working in both directions against an ESP32-WROOM, once the clock was set
before the handshake and the address was in a DNS SAN, as the table says.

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
