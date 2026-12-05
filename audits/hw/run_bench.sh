#!/usr/bin/env bash
# Runs every hardware battery that the current bench can serve and keeps the
# evidence in local/bench-results/<date>/ by default: those files carry USB serial
# numbers and a MAC address, so they stay out of git.  Set OUT_ROOT to change it.
#
#   bash audits/hw/run_bench.sh
#
# Bench assumed (override with environment variables):
#   GATEWAY=192.168.1.23   ESP32-S3 gateway TCP:502 -> RS-485 -> STM32F411 (unit 1)
#   NANO_PORT=/dev/ttyUSB3 Arduino Nano RTU slave on D2/D3, SoftwareSerial 8N1
#   WROOM_PORT=            set to /dev/ttyUSB1 only when the WROOM runs the RTU slave firmware
# A step that cannot run is recorded as SKIPPED or FAILED and the script goes on.
set -u
cd "$(dirname "$0")/../.." || exit 1
GATEWAY="${GATEWAY:-192.168.1.23}"
GATEWAY_PORT="${GATEWAY_PORT:-502}"
NANO_PORT="${NANO_PORT:-/dev/ttyUSB3}"   # only when a Nano slave is really there
WROOM_PORT="${WROOM_PORT:-}"
SOAK="${SOAK:-1000}"
PY="${PYTHON:-python3}"
STAMP="$(date +%Y%m%d-%H%M%S)"
OUT="${OUT_ROOT:-local/bench-results}/$STAMP"
mkdir -p "$OUT"
SUMMARY="$OUT/00-summary.txt"
say() { echo "$*" | tee -a "$SUMMARY"; }

# TCP connect check (works where ping is missing or ICMP is filtered)
reach() { $PY -c "import socket,sys; socket.create_connection((sys.argv[1], int(sys.argv[2])), 3).close()" "$1" "$2" 2>/dev/null; }
say "Modbus for All MCUs - bench run $STAMP"
say "commit: $(git rev-parse --short HEAD 2>/dev/null || echo unknown)  dirty files: $(git status --porcelain 2>/dev/null | wc -l)"
say "host: $(uname -srm)   python: $($PY --version 2>&1)"
{
  echo "== serial devices"; ls -l /dev/ttyUSB* /dev/ttyACM* 2>&1
  echo; echo "== lsusb"; lsusb 2>&1
  echo; echo "== by-id"; ls -l /dev/serial/by-id/ 2>&1
  echo; echo "== route to gateway"; reach "$GATEWAY" "$GATEWAY_PORT" && echo "TCP $GATEWAY:$GATEWAY_PORT reachable" || echo "TCP $GATEWAY:$GATEWAY_PORT NOT reachable"
} > "$OUT/01-environment.txt"
$PY -c "import serial" 2>/dev/null || say "NOTE: pyserial is missing (pip install pyserial); serial steps will fail"

step() {   # step <name> <command...>
  local name="$1"; shift
  local log="$OUT/$name.txt"
  echo; echo "### $name"
  "$@" > "$log" 2>&1
  local code=$?
  tail -n 4 "$log"
  if   [ $code -eq 0 ]; then say "PASSED   $name"
  elif [ $code -eq 2 ]; then say "NO-REPLY $name (device did not answer; see $log)"
  else                       say "FAILED   $name (exit $code; see $log)"; fi
}
skip() { say "SKIPPED  $1 ($2)"; }

# --- STM32F411 behind the ESP32-S3 gateway (TCP -> RS-485)
if reach "$GATEWAY" "$GATEWAY_PORT"; then
  step 10-auditor-gateway-f411 $PY audits/hw/auditor_battery.py tcp "$GATEWAY" --port "$GATEWAY_PORT" --soak "$SOAK" --label "$STAMP-s3-gateway-f411"
  if [ "$GATEWAY_PORT" = 502 ]; then
    step 11-editor-gateway           $PY scripts/hw/battery_gateway.py "$GATEWAY"
    step 12-editor-slave-via-gateway $PY scripts/hw/battery_slave_via_gateway.py "$GATEWAY"
  fi
else
  skip 10-auditor-gateway-f411 "no TCP connection to $GATEWAY:$GATEWAY_PORT"
fi

# --- Arduino Nano, RTU slave on SoftwareSerial (8N1)
if [ -e "$NANO_PORT" ]; then
  step 20-auditor-nano $PY audits/hw/auditor_battery.py rtu "$NANO_PORT" --parity N --soak "$SOAK" --label "$STAMP-nano"
  step 21-editor-nano  $PY scripts/hw/battery_rtu_slave.py "$NANO_PORT" --board nano --parity none
else
  skip 20-auditor-nano "$NANO_PORT not present"
fi

# --- ESP32-WROOM as RTU slave (only when that firmware is loaded)
if [ -n "$WROOM_PORT" ] && [ -e "$WROOM_PORT" ]; then
  step 30-auditor-wroom $PY audits/hw/auditor_battery.py rtu "$WROOM_PORT" --soak "$SOAK" --label "$STAMP-wroom"
  step 31-editor-wroom  $PY scripts/hw/battery_rtu_slave.py "$WROOM_PORT" --board wroom
else
  skip 30-auditor-wroom "WROOM_PORT not set; the board runs another firmware"
fi

# --- the gateway again after everything else: it must still be healthy
if reach "$GATEWAY" "$GATEWAY_PORT"; then
  step 40-auditor-gateway-second-pass $PY audits/hw/auditor_battery.py tcp "$GATEWAY" --port "$GATEWAY_PORT" --soak "$SOAK" --label "$STAMP-s3-gateway-f411-2"
fi

mv "${OUT_ROOT:-local/bench-results}"/*-"$STAMP"-*.log "$OUT"/ 2>/dev/null
echo
echo "================ summary ================"
cat "$SUMMARY"
echo "evidence: $OUT"
