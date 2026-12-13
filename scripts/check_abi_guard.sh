#!/usr/bin/env bash
# T-1: a build switch written in the sketch must not build.
#
# MODBUS_ENABLE_* decide what the compiled library is.  A #define in the sketch reaches
# the sketch and not the library; before MODBUS_ABI existed that built fine and the two
# disagreed about sizeof(modbus::Server).  This check proves three things on an Uno:
#   1. an unmodified example links;
#   2. the same example with "#define MODBUS_ENABLE_DIAGNOSTICS 1" pasted above its
#      includes does NOT link, and the error names the namespace (cfg_...dg1...);
#   3. the same switch given to the build links.
set -euo pipefail
cd "$(dirname "$0")/.."
PIO="${PIO:-pio}"
EX=examples/SlaveReadWriteCore/SlaveReadWriteCore.ino
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

if ! "$PIO" ci --board=uno --lib=. "$EX" >"$TMP/1.log" 2>&1; then
    echo "FAIL: the unmodified example does not build"; tail -5 "$TMP/1.log"; exit 1
fi

mkdir "$TMP/mismatch"
{ echo "#define MODBUS_ENABLE_DIAGNOSTICS 1"; cat "$EX"; } > "$TMP/mismatch/mismatch.ino"
if "$PIO" ci --board=uno --lib=. "$TMP/mismatch/mismatch.ino" >"$TMP/2.log" 2>&1; then
    echo "FAIL: a sketch-level #define of a build switch still links"; exit 1
fi
if ! grep -q "undefined reference to .modbus::cfg_fr0_id0_dg1_ow1_bt0_mp2_ep4_mr4_ms4_gp2::Server" "$TMP/2.log"; then
    echo "FAIL: the build broke, but not with the expected link error"; tail -5 "$TMP/2.log"; exit 1
fi

# 4. A size that sets a class layout (here the poll table of the easy layer) behaves the
#    same way: a sketch-level #define must not link, as a build option it must.
EXM=examples/FirstRtuMaster/FirstRtuMaster.ino
mkdir "$TMP/polls"
{ echo "#define MODBUS_EASY_POLLS 8"; cat "$EXM"; } > "$TMP/polls/polls.ino"
if "$PIO" ci --board=uno --lib=. "$TMP/polls/polls.ino" >"$TMP/4.log" 2>&1; then
    echo "FAIL: a sketch-level #define MODBUS_EASY_POLLS still links"; exit 1
fi
if ! grep -q "undefined reference to .modbus::cfg_fr0_id0_dg0_ow1_bt0_mp2_ep8_mr4_ms4_gp2::" "$TMP/4.log"; then
    echo "FAIL: MODBUS_EASY_POLLS broke the build, but not with the expected link error"; tail -5 "$TMP/4.log"; exit 1
fi
if ! "$PIO" ci --board=uno --lib=. -O "build_flags=-DMODBUS_EASY_POLLS=8" "$EXM" >"$TMP/5.log" 2>&1; then
    echo "FAIL: MODBUS_EASY_POLLS given to the build does not link"; tail -5 "$TMP/5.log"; exit 1
fi

if ! "$PIO" ci --board=uno --lib=. -O "build_flags=-DMODBUS_ENABLE_DIAGNOSTICS=1" "$EX" >"$TMP/3.log" 2>&1; then
    echo "FAIL: the switch given to the build does not link"; tail -5 "$TMP/3.log"; exit 1
fi
echo "  ABI guard: plain build links, sketch-level #define is refused (switch and size), build option links."
