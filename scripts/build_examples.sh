#!/usr/bin/env bash
# Build the example matrix with PlatformIO.
set -u
cd "$(dirname "$0")/.." || exit 1
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
command -v "$PIO" >/dev/null 2>&1 || PIO=pio
LOG="$(mktemp -t modbus_examples.XXXXXX)"
trap 'rm -f "$LOG"' EXIT
ok=0; bad=0; failed=()
compile() {
    local ex="$1" board="$2" max_ram="${3:-0}"
    local name="${ex##*/}"          # "es/EsclavoLeerEscribir" -> "EsclavoLeerEscribir"
    printf '  %-26s %-22s ' "$ex" "$board"
    if "$PIO" ci --board="$board" --lib=. "examples/$ex/$name.ino" >"$LOG" 2>&1; then
        local ram
        ram=$(grep -o 'used [0-9]* bytes' "$LOG" | head -1 | awk '{print $2}')
        if [ -n "$ram" ]; then
            printf 'RAM=%s ' "$ram"
            if [ "$max_ram" -gt 0 ] && [ "$ram" -gt "$max_ram" ]; then
                echo "FAIL (RAM > $max_ram)"; bad=$((bad+1)); failed+=("$ex ($board RAM $ram)")
                return
            fi
        elif [ "$max_ram" -gt 0 ]; then
            echo "FAIL (no RAM report)"; bad=$((bad+1)); failed+=("$ex ($board no RAM)")
            return
        fi
        echo OK; ok=$((ok+1))
    else
        echo FAIL; bad=$((bad+1)); failed+=("$ex ($board)")
        tail -12 "$LOG" | sed 's/^/      /'
    fi
}
echo "Building examples"
compile RtuServer uno 1600
compile RtuServerDeRe uno 1700
compile RtuServerOnWrite uno 1800
compile EasyRtuSlave uno 1800
compile EasyRtuMaster uno 1900
compile RtuClient uno 1600
compile RtuServer nanoatmega328 1600
compile RtuClient nanoatmega328 1600
compile RtuServer bluepill_f103c8
compile RtuClient bluepill_f103c8
compile AsciiServer uno 1600
compile AsciiClient uno 1600
compile AsciiServer bluepill_f103c8
compile EasyRtuSlave bluepill_f103c8
compile EasyRtuMaster bluepill_f103c8
compile AsciiClient bluepill_f103c8
for ex in TcpServer TcpClient TlsClient Aggregator GatewayRtuToTcp GatewayTcpToRtu GatewayTcpToTcp GatewayRtuToRtu; do
    compile "$ex" esp32doit-devkit-v1
done
compile EasyRtuSlave esp32doit-devkit-v1
compile EasyRtuMaster esp32doit-devkit-v1
compile TlsServer nodemcuv2
# "ESP32 Dev Module" does not define LED_BUILTIN; every example that drives the LED is
# built on it too, so the fallback in the sketches stays honest.
for ex in RtuServer RtuClient RtuServerOnWrite RtuServerDeRe AsciiServer AsciiClient \
          EasyRtuSlave EasyRtuMaster TcpServer TcpClient TlsClient; do
    compile "$ex" esp32dev
done
# ESP8266: the easy layer and the TCP server.  ModbusEasy.h did not compile here until
# P1; without these three the matrix could not see it.
compile EasyRtuSlave nodemcuv2
compile EasyRtuMaster nodemcuv2
compile TcpServer nodemcuv2
# New bilingual examples: every one of them builds on the four reference boards.
# RTU examples: the four reference boards, plus two that the matrix did not build and
# that did not compile: esp32dev ("ESP32 Dev Module" does not define LED_BUILTIN) and
# blackpill_f411ce (the STM32 core has no Serial2 unless the build asks for it).
for ex in SlaveReadWrite es/EsclavoLeerEscribir SlaveReadWriteCore es/EsclavoLeerEscribirNucleo \
          MasterReadWrite es/MaestroLeerEscribir \
          MasterReadWriteCore es/MaestroLeerEscribirNucleo; do
    for board in uno nanoatmega328new nodemcuv2 esp32doit-devkit-v1 esp32dev blackpill_f411ce; do
        compile "$ex" "$board"
    done
done
# TCP examples: only the two boards that have a network interface.
for ex in TcpSlaveReadWrite es/EsclavoLeerEscribirTcp RtuToTcpBridge es/PuenteRtuATcp; do
    for board in nodemcuv2 esp32doit-devkit-v1 esp32dev; do
        compile "$ex" "$board"
    done
done
# The whole function table in one slave.  On the 2 KB boards it must fit with the default
# options, and the cap keeps it honest (838 B measured on an Uno).
for ex in ServerAllFunctions es/ServidorTodasLasFunciones; do
    compile "$ex" uno 1000
    compile "$ex" nanoatmega328new 1000
    for board in nodemcuv2 esp32doit-devkit-v1 esp32dev esp32-s3-devkitc-1 blackpill_f411ce; do
        compile "$ex" "$board"
    done
done
# The master that walks the whole function table (1143 B measured on an Uno).
for ex in ClientAllFunctions es/ClienteTodasLasFunciones; do
    compile "$ex" uno 1300
    compile "$ex" nanoatmega328new 1300
    for board in nodemcuv2 esp32dev esp32-s3-devkitc-1 blackpill_f411ce; do
        compile "$ex" "$board"
    done
done

# The four sketches of docs/GETTING_STARTED.md.  RTU: the boards a beginner is most likely
# to have, with a RAM cap on the 2 KB ones (708 B and 1085 B measured on an Uno).
for ex in FirstRtuSlave es/PrimerEsclavoRtu; do
    compile "$ex" uno 900
    compile "$ex" nanoatmega328new 900
    # Mega 2560: the bus on Serial1, the USB free for the serial monitor.
    for board in megaatmega2560 nodemcuv2 esp32dev esp32-s3-devkitc-1 blackpill_f411ce; do
        compile "$ex" "$board"
    done
done
for ex in FirstRtuMaster es/PrimerMaestroRtu; do
    compile "$ex" uno 1300
    compile "$ex" nanoatmega328new 1300
    for board in megaatmega2560 nodemcuv2 esp32dev esp32-s3-devkitc-1 blackpill_f411ce; do
        compile "$ex" "$board"
    done
done
# The same pair with the bus on SoftwareSerial: Uno and Nano only (873 B and 1278 B measured).
for ex in FirstRtuSlaveSoftSerial es/PrimerEsclavoRtuSoftSerial; do
    compile "$ex" uno 1100
    compile "$ex" nanoatmega328new 1100
done
for ex in FirstRtuMasterSoftSerial es/PrimerMaestroRtuSoftSerial; do
    compile "$ex" uno 1500
    compile "$ex" nanoatmega328new 1500
done
# TCP: the boards with WiFi.
for ex in FirstTcpSlave es/PrimerEsclavoTcp FirstTcpMaster es/PrimerMaestroTcp; do
    for board in nodemcuv2 esp32dev esp32-s3-devkitc-1; do
        compile "$ex" "$board"
    done
done

# RP2040 with the Earle Philhower core (the one that delivers UART bytes one by one; the
# Mbed core delivers them four at a time, too late for RTU timing).  The platform comes from
# a separate repository, so CI does not build it: the bench sets MODBUS_MATRIX_RP2040=1.
if [ "${MODBUS_MATRIX_RP2040:-0}" = "1" ]; then
    RP_INI="$(mktemp -t modbus_rp2040.XXXXXX)"
    printf '%s\n' '[env:rp2040zero]' \
        'platform = https://github.com/maxgerhardt/platform-raspberrypi.git' \
        'board = waveshare_rp2040_zero' 'framework = arduino' \
        'board_build.core = earlephilhower' > "$RP_INI"
    for ex in FirstRtuSlave es/PrimerEsclavoRtu FirstRtuMaster es/PrimerMaestroRtu; do
        name="${ex##*/}"
        printf '  %-26s %-22s ' "$ex" "rp2040zero (earle)"
        if "$PIO" ci -c "$RP_INI" --lib=. "examples/$ex/$name.ino" >"$LOG" 2>&1; then
            echo OK; ok=$((ok+1))
        else
            echo FAIL; bad=$((bad+1)); failed+=("$ex (rp2040 earle)"); tail -12 "$LOG" | sed 's/^/      /'
        fi
    done
    rm -f "$RP_INI"
fi

echo "OK: $ok | FAIL: $bad"
if [ "$bad" -ne 0 ]; then printf '  %s\n' "${failed[@]}"; exit 1; fi
