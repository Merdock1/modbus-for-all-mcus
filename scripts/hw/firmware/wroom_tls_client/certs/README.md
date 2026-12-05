# Lab certificates

Generated with `bash scripts/hw/gen_certs.sh <dir>`, which also rewrites
`../src/certs.h` with the CA, the client certificate and the client key that the
sketch embeds.

Committed here: `ca.crt`, `client.crt` and `server.crt` (public material, so the
bench output can be traced to a known CA).

**Not committed:** every `*.key`, including the CA private key. Run
`gen_certs.sh` to produce them; the script leaves `ca.key` in its output
directory and never copies it into this folder.

These certificates are for a lab bench only. They are RSA-2048, valid for 825
days, and the CA is self-signed: never use them outside the test setup.
