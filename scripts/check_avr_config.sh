#!/usr/bin/env bash
# A11-1: MODBUS_SMALL_RAM must not depend on include order.
#
# Config.h decides whether an AVR is a small-RAM part from RAMEND - RAMSTART.  Those
# names live in <avr/io.h>.  If Config.h did not pull it in, a translation unit that
# included Config.h before anything else fell into the "AVR without RAMEND" branch and
# compiled different feature switches than the rest of the program -- on a Mega that is
# two views of the same struct with different sizes.
#
# It must run after anything that installs the avr toolchain (the AVR RAM budget step
# builds with it, so order matters in CI).
# This compiles a file that includes ONLY Config.h, for both a small and a large AVR,
# and asserts the answer.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GXX="${AVR_GXX:-$HOME/.platformio/packages/toolchain-atmelavr/bin/avr-g++}"
if [ ! -x "$GXX" ]; then
    echo "avr-g++ not found at $GXX (set AVR_GXX or install the atmelavr platform)" >&2
    exit 2
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

check() {
    local mcu="$1" want="$2" cpu="$3"
    cat > "$TMP/probe.cpp" <<CPP
/* Only Config.h, nothing else: this is the include order that used to break. */
#include "modbus/Config.h"
static_assert(MODBUS_SMALL_RAM == $want,
              "MODBUS_SMALL_RAM has the wrong value for this part");
CPP
    if "$GXX" -mmcu="$mcu" -DF_CPU="${cpu}UL" -Os -std=gnu++11 -Isrc -c \
            "$TMP/probe.cpp" -o "$TMP/probe.o" 2>"$TMP/err"; then
        echo "  $mcu: MODBUS_SMALL_RAM == $want  OK"
    else
        echo "  $mcu: FAILED" >&2
        cat "$TMP/err" >&2
        return 1
    fi
}

echo "AVR configuration checks"
check atmega328p  1 16000000
check atmega2560  0 16000000
echo "All AVR configuration checks passed."
