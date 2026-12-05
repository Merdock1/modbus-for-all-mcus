#!/usr/bin/env bash
# Enforces the bench policy: every firmware must identify its board, in HR0 for
# a slave and in the console tag for any board.  Run it after adding a firmware.
#
#   bash scripts/hw/check_identities.sh
set -u
cd "$(dirname "$0")/firmware" || exit 1
fail=0
printf "%-22s %-8s %-10s %s\n" FIRMWARE boardId BOARD_TAG STATUS
for d in */; do
  n="${d%/}"
  src="$n/src/main.cpp"
  [ -f "$src" ] || continue
  id=$(grep -c "boardId(" "$src")
  tag=$(grep -c "define BOARD_TAG" "$src")
  if [ "$id" -gt 0 ] && [ "$tag" -gt 0 ]; then
    status=OK
  else
    status="MISSING"
    fail=1
  fi
  printf "%-22s %-8s %-10s %s\n" "$n" \
    "$([ "$id" -gt 0 ] && echo yes || echo NO)" \
    "$([ "$tag" -gt 0 ] && echo yes || echo NO)" "$status"
done
if [ "$fail" -ne 0 ]; then
  echo
  echo "Every bench firmware must name its board: HR0 = boardId(...) for a slave,"
  echo "BOARD_TAG before every console line.  See scripts/hw/firmware/board_id.h."
  exit 1
fi
echo
echo "All firmwares identify their board."
