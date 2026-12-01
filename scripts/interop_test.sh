#!/usr/bin/env bash
# Host interoperability: C++ POSIX Modbus/TCP server + independent Python client.
set -euo pipefail
cd "$(dirname "$0")/.."
TMP="$(mktemp -d -t modbus-interop.XXXXXX)"
trap 'rm -rf "$TMP"' EXIT
g++ -std=gnu++11 -Wall -Wextra -Werror -Isrc \
    test/test_interop/posix_server.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
    -o "$TMP/interop-server"
python3 test/test_interop/client.py "$TMP/interop-server"
