#!/usr/bin/env bash
# Checks that every bilingual example pair is really a pair.
#
# For each line of examples/PAIRS.txt:
#   - both files exist;
#   - the body of loop() is at most MAX_LOOP_LINES lines, not counting blank lines or
#     comments -- the point is that the part a reader has to understand fits on screen;
#   - the two languages have the same number of code lines, so a translation that grows
#     legs is caught.
#
# Exit code: 0 when everything passes, 1 when something does not, 2 when the list itself
# is malformed.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 2
PAIRS="${PAIRS_FILE:-examples/PAIRS.txt}"
MAX_LOOP_LINES="${MAX_LOOP_LINES:-25}"
EXAMPLES="${EXAMPLES_ROOT:-examples}"

if [ ! -f "$PAIRS" ]; then
    echo "missing $PAIRS" >&2
    exit 2
fi

python3 - "$PAIRS" "$MAX_LOOP_LINES" "$EXAMPLES" <<'PY'
import os
import re
import sys

pairs_file, max_loop, examples_root = sys.argv[1], int(sys.argv[2]), sys.argv[3]

def strip_noise(line):
    """The line without its comment part, right-stripped."""
    out = []
    in_block = False
    i = 0
    while i < len(line):
        if in_block:
            if line.startswith('*/', i):
                in_block = False
                i += 2
            else:
                i += 1
            continue
        if line.startswith('/*', i):
            in_block = True
            i += 2
            continue
        if line.startswith('//', i):
            break
        out.append(line[i])
        i += 1
    return ''.join(out).rstrip()

def code_lines(text):
    """Non-blank lines that carry code."""
    n = 0
    in_block = False
    for raw in text.splitlines():
        s = raw.strip()
        if in_block:
            if '*/' in s:
                in_block = False
                rest = s.split('*/', 1)[1].strip()
                if rest and not rest.startswith('//'):
                    n += 1
            continue
        if not s:
            continue
        if s.startswith('//'):
            continue
        if s.startswith('/*'):
            if '*/' not in s:
                in_block = True
                continue
            rest = s.split('*/', 1)[1].strip()
            if rest and not rest.startswith('//'):
                n += 1
            continue
        n += 1
    return n

def loop_body(text):
    """Source between the outer braces of loop(), or None."""
    m = re.search(r'\bvoid\s+loop\s*\(\s*(?:void\s*)?\)', text)
    if not m:
        return None
    i = text.find('{', m.end())
    if i < 0:
        return None
    depth = 0
    for j in range(i, len(text)):
        if text[j] == '{':
            depth += 1
        elif text[j] == '}':
            depth -= 1
            if depth == 0:
                return text[i + 1:j]
    return None

failures = []
checked = 0
for raw in open(pairs_file, encoding='utf-8'):
    line = raw.strip()
    if not line or line.startswith('#'):
        continue
    parts = line.split()
    if len(parts) != 2:
        failures.append('%s: expected "english-dir spanish-dir"' % line)
        continue
    en_dir, es_dir = parts
    en = os.path.join('examples', en_dir, en_dir + '.ino')
    es = os.path.join('examples', 'es', es_dir, es_dir + '.ino')
    checked += 1
    missing = [p for p in (en, es) if not os.path.isfile(p)]
    if missing:
        failures.append('%s: missing %s' % (line, ', '.join(missing)))
        continue
    bodies = {}
    for label, path in (('en', en), ('es', es)):
        text = open(path, encoding='utf-8').read()
        body = loop_body(text)
        if body is None:
            failures.append('%s: %s has no loop()' % (line, path))
            continue
        n = code_lines(body)
        bodies[label] = n
        if n > max_loop:
            failures.append('%s: loop() in %s has %d code lines, limit %d'
                            % (line, path, n, max_loop))
        if code_lines(text) == 0:
            failures.append('%s: %s has no code' % (line, path))
    if 'en' in bodies and 'es' in bodies:
        whole = [code_lines(open(p, encoding='utf-8').read()) for p in (en, es)]
        if whole[0] != whole[1]:
            failures.append('%s: %d code lines in English against %d in Spanish'
                            % (line, whole[0], whole[1]))

# --- every example, not only the pairs: the bus port and begin() must be the same object --
SERIAL_NAMES = {'Serial', 'Serial1', 'Serial2', 'Serial3', 'Serial4',
                'Serial5', 'Serial6', 'Serial7', 'MB_SERIAL'}
ENGLISH = ('the', 'and', 'with', 'from', 'this', 'that', 'when', 'where',
           'which', 'write', 'read', 'line')

def serial_port(text):
    for pat in (r'modbus::RtuPort\s+\w+\s*\(\s*([A-Za-z_]\w*)',
                r'ModbusRtuSlave\s+\w+\s*\(\s*([A-Za-z_]\w*)',
                r'ModbusRtuMaster\s+\w+\s*\(\s*([A-Za-z_]\w*)',
                r'modbus::RtuClient\s+\w+\s*\(\s*([A-Za-z_]\w*)'):
        m = re.search(pat, text)
        if m:
            return m.group(1)
    return None

def opened_ports(text):
    names = set(SERIAL_NAMES)
    for m in re.finditer(r'SoftwareSerial\s+([A-Za-z_]\w*)', text):
        names.add(m.group(1))
    for m in re.finditer(r'HardwareSerial\s+([A-Za-z_]\w*)', text):
        names.add(m.group(1))
    out = set()
    for m in re.finditer(r'\b([A-Za-z_]\w*)\s*\.\s*begin\s*\(([^)]*)\)', text):
        recv, args = m.group(1), m.group(2)
        if recv not in names:
            continue
        if recv == 'Serial' and ',' not in args:
            continue                      # Serial.begin(115200) is the console, not the bus
        out.add(recv)
    return out

examples = 0
for base, _, files in os.walk(examples_root):
    for name in files:
        if not name.endswith('.ino'):
            continue
        path = os.path.join(base, name)
        text = open(path, encoding='utf-8').read()
        examples += 1
        port = serial_port(text)
        if port in SERIAL_NAMES:
            for other in sorted(opened_ports(text)):
                if other != port:
                    failures.append('%s: the serial port is %s but begin() is called on %s'
                                    % (path, port, other))
        if os.sep + 'es' + os.sep in path + os.sep:
            for i, line in enumerate(text.splitlines(), 1):
                if 'READ:' in line or 'WRITE:' in line:
                    continue              # the markers are the same in both languages
                body = line.split('//', 1)[-1] if '//' in line else line
                for word in ENGLISH:
                    if re.search(r'\b' + word + r'\b', body):
                        failures.append('%s:%d: Spanish example has an English comment ("%s")'
                                        % (path, i, word))
                        break

for f in failures:
    print('  FAIL %s' % f)
if failures:
    print('%d pair(s) and %d example(s) checked, %d problem(s).'
          % (checked, examples, len(failures)))
    sys.exit(1)
print('  %d pair(s) checked, loop() within %d lines, same code both languages.' % (checked, max_loop))
print('  %d example(s) checked: the serial port and begin() match, and es/ comments are Spanish.'
      % examples)
PY
status=$?

# The same run also enforces the no-delay() rule, so CI covers it without a new step.
"$ROOT/scripts/check_no_delay.sh" || status=1
# And the code of the getting-started guide must be the code of its examples.
"$ROOT/scripts/check_guide.sh" || status=1
exit $status
