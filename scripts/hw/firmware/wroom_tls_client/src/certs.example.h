// Template for certs.h.  Copy it and fill in the PEM blocks from local/certs/:
//
//   bash scripts/hw/gen_certs.sh          # creates local/certs/*.pem and certs.h
//   cp local/certs/certs.h scripts/hw/firmware/wroom_tls_client/src/certs.h
//
// certs.h is gitignored on purpose: it holds a private key.  Without it this
// firmware does not compile, which is why this template is tracked (audit A10-5).
//
// The key blocks below must stay placeholders.  scripts/check_no_secrets.sh reads
// each block on its own, so pasting a real key here fails CI even though the file
// also contains the word REPLACE_ME.
#pragma once

// Certificate of the CA that signed the bench server, PEM, with \n escapes.
static const char CA_CERT[] =
    "-----BEGIN CERTIFICATE-----\n"
    "REPLACE_ME\n"
    "-----END CERTIFICATE-----\n";

// This client's certificate.
static const char CLIENT_CERT[] =
    "-----BEGIN CERTIFICATE-----\n"
    "REPLACE_ME\n"
    "-----END CERTIFICATE-----\n";

// This client's private key.  NEVER commit a real one.
static const char CLIENT_KEY[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "REPLACE_ME\n"
    "-----END PRIVATE KEY-----\n";
