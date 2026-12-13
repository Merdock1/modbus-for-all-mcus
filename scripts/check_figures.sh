#!/usr/bin/env bash
# A11-5: the numbers in the documentation must match what the tools measure.
#
# This is the third audit in a row that found stale counts in README.md, STATUS.md and
# AVR.md.  Rather than correct them by hand again, this script measures and then checks
# that the documented strings are present.  Run it after any change that moves the test
# count or the AVR budget; CI runs it on every push.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 1
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
command -v "$PIO" >/dev/null 2>&1 || PIO=pio

fail=0
say() { printf '  %-42s %s\n' "$1" "$2"; }
bad() { say "$1" "MISSING: $2"; fail=$((fail + 1)); }

# ---- measured: test counts -------------------------------------------------
count_of() {
    "$PIO" test -e "$1" 2>&1 | grep -oE '[0-9]+ test cases' | head -1 | grep -oE '^[0-9]+'
}
t_native=$(count_of native)
t_transport=$(count_of native-transport)
if [ -z "$t_native" ] || [ -z "$t_transport" ]; then
    echo "  could not run the host tests" >&2
    exit 2
fi
t_total=$((t_native + t_transport))
# test_config runs in both environments, so it is counted twice in the total.
t_config=$("$PIO" test -e native -f test_config 2>&1 | grep -oE '[0-9]+ test cases' | head -1 | grep -oE '^[0-9]+')
t_distinct=$((t_total - ${t_config:-0}))
say "host tests" "$t_native + $t_transport = $t_total ($t_distinct distinct)"

# ---- measured: AVR budget --------------------------------------------------
budget=$(./scripts/avr_budget.sh 2>&1)
ram_of() {
    printf '%s\n' "$budget" | awk -v want="$1" '
        /^== / { section = $0 }
        /static RAM:/ && index(section, want) {
            match($0, /static RAM: [0-9]+/); s = substr($0, RSTART, RLENGTH); sub(/static RAM: /, "", s); print s; exit
        }'
}
ram_server=$(ram_of "AVR server")
ram_client=$(ram_of "AVR client")
ram_ascii_s=$(ram_of "AVR ascii_server")
ram_ascii_c=$(ram_of "AVR ascii_client")
if [ -z "$ram_server" ]; then
    echo "  could not read the AVR budget" >&2
    exit 2
fi
say "AVR static RAM" "server $ram_server, client $ram_client, ascii $ram_ascii_s/$ram_ascii_c"

# ---- documented: the strings that must be there ----------------------------
need() {
    local file="$1" text="$2" label="$3"
    if grep -qF -- "$text" "$file"; then
        say "$label" "ok ($file)"
    else
        bad "$label" "$file should contain: $text"
    fi
}

need README.md            "**$t_total host tests**"          "README.md test count"
need docs/STATUS.md       "| Host tests | **$t_total**"      "STATUS.md test count"
need docs/es/STATUS.md    "| Tests host | **$t_total**"      "es/STATUS.md test count"
need docs/STATUS.md       "RTU server $ram_server B; RTU client $ram_client B" "STATUS.md AVR budget"
need README.md            "Nano: $ram_server B server, $ram_client B client"   "README.md AVR budget"
need docs/AVR.md          "| Static RAM (\`RtuServer\` equivalent) | $ram_server / 2048 |" "AVR.md static RAM"
need docs/es/AVR.md       "| RAM estática (\`RtuServer\` equivalente) | $ram_server / 2048 |" "es/AVR.md static RAM"
need docs/STATUS.md       "ASCII server $ram_ascii_s B; ASCII client $ram_ascii_c B" "STATUS.md ASCII budget"
need README.md            "**$t_total host tests** ($t_distinct distinct)" "README.md distinct count"
need docs/STATUS.md       "$t_distinct distinct, because $t_config configuration tests" "STATUS.md distinct count"
need docs/es/STATUS.md    "$t_distinct distintos, porque $t_config pruebas de configuración" "es/STATUS.md distinct count"
need docs/es/STATUS.md    "RTU servidor $ram_server B; cliente RTU $ram_client B; ASCII servidor $ram_ascii_s B; cliente ASCII $ram_ascii_c B" "es/STATUS.md AVR budget"
need README.es.md         "servidor RTU $ram_server B, cliente RTU" "README.es.md AVR server"
need README.es.md         "$ram_client B, servidor ASCII $ram_ascii_s B, cliente ASCII $ram_ascii_c B" "README.es.md AVR rest"
need docs/AVR.md          "| Static RAM (\`RtuClient\` equivalent) | $ram_client / 2048 |" "AVR.md client RAM"
need docs/es/AVR.md       "| RAM estática (\`RtuClient\` equivalente) | $ram_client / 2048 |" "es/AVR.md client RAM"

if [ "$fail" -ne 0 ]; then
    echo
    echo "Documentation figures are stale.  Update the lines above to the measured values." >&2
    exit 1
fi
echo "Documentation figures match the measurements."
