#!/usr/bin/env bash
# C5 guard: build the RTU server/client for ATmega328P and check static RAM
# and the worst stack frame of the library.
set -euo pipefail
cd "$(dirname "$0")/.."
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
[ -x "$PIO" ] || PIO=pio
TOOLCHAIN="$HOME/.platformio/packages/toolchain-atmelavr/bin"
SIZE="$TOOLCHAIN/avr-size"
TMP="$(mktemp -d -t modbus-avr-budget.XXXXXX)"
trap 'rm -rf "$TMP"' EXIT

prepare() {
    local name="$1"
    mkdir -p "$TMP/$name/lib/Modbus/src" "$TMP/$name/src"
    cp -r src/modbus "$TMP/$name/lib/Modbus/src/"
    cp src/ModbusForAllMCUs.h "$TMP/$name/lib/Modbus/src/"
    cp library.properties "$TMP/$name/lib/Modbus/"
    cat > "$TMP/$name/platformio.ini" <<'INI'
[env:uno]
platform = atmelavr
board = uno
framework = arduino
lib_extra_dirs = lib
build_flags = -fstack-usage -fno-lto
build_unflags = -flto
monitor_speed = 115200
INI
}

server_main() {
    cat > "$TMP/$1/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
uint16_t holdingValues[1] = {1234};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::RtuPort port(Serial, -1, true, 9600);
modbus::Server server(port, bank, 1);
void setup() { Serial.begin(9600); bank.addBlock(modbus::Area::Holding, 0, holdingValues, 1); server.begin(); }
void loop() { server.task(); }
CPP
}
client_main() {
    cat > "$TMP/$1/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
modbus::RtuPort port(Serial, -1, true, 9600);
modbus::Client client(port, millis, 1000);
uint16_t value;
void setup() { Serial.begin(9600); port.begin(); }
void loop() { client.readHolding(1, 0, 1, &value); client.task(); }
CPP
}
ascii_server_main() {
    cat > "$TMP/$1/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>
uint16_t holdingValues[1] = {1234};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
modbus::AsciiPort port(Serial, -1, true, 9600);
modbus::Server server(port, bank, 1);
void setup() { Serial.begin(9600); bank.addBlock(modbus::Area::Holding, 0, holdingValues, 1); server.begin(); }
void loop() { server.task(); }
CPP
}
ascii_client_main() {
    cat > "$TMP/$1/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>
modbus::AsciiPort port(Serial, -1, true, 9600);
modbus::Client client(port, millis, 1000);
uint16_t value;
void setup() { Serial.begin(9600); port.begin(); }
void loop() { client.readHolding(1, 0, 1, &value); client.task(); }
CPP
}

build_and_check() {
    local name="$1" static_limit="$2" stack_limit="$3"
    prepare "$name"
    "$name" 2>/dev/null || true
    case "$name" in
        server) server_main "$name" ;;
        client) client_main "$name" ;;
        ascii_server) ascii_server_main "$name" ;;
        ascii_client) ascii_client_main "$name" ;;
    esac
    echo "== AVR $name =="
    (cd "$TMP/$name" && "$PIO" run >/dev/null)
    local elf="$TMP/$name/.pio/build/uno/firmware.elf"
    local text data bss dec hex total
    read -r text data bss dec hex < <("$SIZE" "$elf" | tail -1)
    total=$((data + bss))
    local build="$TMP/$name/.pio/build/uno"
    if ! grep -Rqs 'Pdu::process' "$build" --include='*.su'; then
        echo "ERROR: no stack-usage output"; exit 1
    fi
    local pdu_frame server_frame rtu_frame client_frame
    pdu_frame=$(grep -Rh 'Pdu::process' "$build" --include='*.su' | awk '{print $(NF-1)}' | head -1 || true)
    server_frame=$(grep -Rh 'Server::task' "$build" --include='*.su' | awk '{print $(NF-1)}' | head -1 || true)
    rtu_frame=$(grep -Rh 'RtuPort::parse' "$build" --include='*.su' | awk '{print $(NF-1)}' | head -1 || true)
    client_frame=$(grep -Rh 'Client::task' "$build" --include='*.su' | awk '{print $(NF-1)}' | head -1 || true)
    [ -n "$pdu_frame" ] || pdu_frame=0
    [ -n "$server_frame" ] || server_frame=0
    [ -n "$rtu_frame" ] || rtu_frame=0
    [ -n "$client_frame" ] || client_frame=0
    local worst=$((pdu_frame > server_frame ? pdu_frame : server_frame))
    worst=$((worst > rtu_frame ? worst : rtu_frame))
    worst=$((worst > client_frame ? worst : client_frame))
    echo "  static RAM: $total / 2048 (limit $static_limit)"
    echo "  stack frames: Pdu=$pdu_frame Server=$server_frame RtuParse=$rtu_frame ClientTask=$client_frame (limit $stack_limit)"
    [ "$total" -le "$static_limit" ] || { echo "ERROR: static RAM over budget"; exit 1; }
    [ "$worst" -le "$stack_limit" ] || { echo "ERROR: stack over budget"; exit 1; }
}

build_and_check server 1600 400
build_and_check client 1600 400
build_and_check ascii_server 1600 400
build_and_check ascii_client 1600 400

# The onWrite switch must compile out cleanly on the smallest target.
check_on_write_off() {
    local name="onwrite_off"
    prepare "$name"
    sed -i 's/build_flags = /build_flags = -DMODBUS_ENABLE_ON_WRITE=0 /' "$TMP/$name/platformio.ini"
    server_main "$name"
    (cd "$TMP/$name" && "$PIO" run >/dev/null)
    echo "AVR onWrite=0 build OK"
}
check_on_write_off
# F-1 guard: printing a diagnostic must not pull the texts into RAM.
# On AVR the literals live in flash, so reading a diagnostic may cost only a
# few bytes of code, never a copy of every string into RAM.
check_text_budget() {
    local base="$TMP/text_plain" print="$TMP/text_print"
    for d in "$base" "$print"; do
        mkdir -p "$d/lib/Modbus/src" "$d/src"
        cp -r src/modbus "$d/lib/Modbus/src/"
        cp src/ModbusForAllMCUs.h "$d/lib/Modbus/src/"
        cp library.properties "$d/lib/Modbus/"
        cp -f "$TMP/server/platformio.ini" "$d/platformio.ini"
    done
    cat > "$base/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
volatile int keep;
void setup() {}
void loop() { keep = static_cast<int>(modbus::Result::Timeout); }
CPP
    cat > "$print/src/main.cpp" <<'CPP'
#include <Arduino.h>
#include <modbus/Modbus.h>
volatile modbus::Text keep;
void setup() {}
void loop() { static uint8_t n; ++n; keep = modbus::toString(static_cast<modbus::Result>(n)); }
CPP
    local dir
    for dir in "$base" "$print"; do (cd "$dir" && "$PIO" run >/dev/null); done
    local size base_ram print_ram
    size() {
        local elf="$1/.pio/build/uno/firmware.elf" text data bss
        read -r text data bss _ _ < <("$SIZE" "$elf" | tail -1)
        echo $((data + bss))
    }
    base_ram=$(size "$base")
    print_ram=$(size "$print")
    local delta=$((print_ram - base_ram))
    echo "== AVR toString text budget =="
    echo "  RAM without toString: $base_ram B; with toString: $print_ram B; delta $delta B (limit 16)"
    [ "$delta" -le 16 ] || { echo "ERROR: toString() copied texts to RAM"; exit 1; }
}
check_text_budget

echo "AVR budget OK"
