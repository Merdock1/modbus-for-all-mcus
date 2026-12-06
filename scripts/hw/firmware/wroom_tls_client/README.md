# ESP32-WROOM TLS client

Mutual TLS against the PC server in `scripts/hw/tls_server.py`.

## Before building

`src/certs.h` is **not** in the repository: it holds a private key.  Without it
this firmware does not compile, so:

```bash
bash scripts/hw/gen_certs.sh                       # writes local/certs/certs.h
cp local/certs/certs.h src/certs.h
```

`src/certs.example.h` is the tracked template and shows the three blocks the file
must define: `CA_CERT`, `CLIENT_CERT`, `CLIENT_KEY`.

`scripts/check_no_secrets.sh` checks each key block on its own, so pasting a real
key into the template fails CI even though the file also contains `REPLACE_ME`.

## Measured

Mutual authentication against the PC server: `TLS connect=1 handshake=1311 ms`,
and the server logs the client CN.  Details in `docs/TLS.md`.
