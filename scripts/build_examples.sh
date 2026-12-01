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
    local ex="$1" board="$2"
    printf '  %-26s %-22s ' "$ex" "$board"
    if "$PIO" ci --board="$board" --lib=. "examples/$ex/$ex.ino" >"$LOG" 2>&1; then
        echo OK; ok=$((ok+1))
    else
        echo FAIL; bad=$((bad+1)); failed+=("$ex ($board)")
        tail -12 "$LOG" | sed 's/^/      /'
    fi
}
echo "Building examples"
compile RtuServer uno
compile RtuClient uno
compile RtuServer nanoatmega328
compile RtuClient nanoatmega328
compile RtuServer bluepill_f103c8
compile RtuClient bluepill_f103c8
compile AsciiServer uno
compile AsciiClient uno
compile AsciiServer bluepill_f103c8
compile AsciiClient bluepill_f103c8
for ex in TcpServer TcpClient TlsClient Aggregator GatewayRtuToTcp GatewayTcpToRtu GatewayTcpToTcp GatewayRtuToRtu; do
    compile "$ex" esp32doit-devkit-v1
done
compile TlsServer nodemcuv2
echo "OK: $ok | FAIL: $bad"
if [ "$bad" -ne 0 ]; then printf '  %s\n' "${failed[@]}"; exit 1; fi
