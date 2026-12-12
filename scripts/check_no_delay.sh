#!/usr/bin/env bash
# No delay() in the examples or in the library.
#
# A Modbus node has to call task() on every pass of loop(); a delay() anywhere in a sketch
# is the first thing that breaks it, and an example that uses one teaches it.  This check
# reads the code of every example and of src/, with comments removed, and fails on a call
# to delay().  delayMicroseconds() is not delay(): the serial ports use it for the bus
# timing the specification asks for (docs/PROTOCOL.md, "Transmission waits"), and it is
# allowed in src/modbus/transport/ only.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 2

python3 - <<'PY'
import glob, re, sys

def code_only(text):
    text = re.sub(r'/\*.*?\*/', lambda m: '\n' * m.group(0).count('\n'), text, flags=re.S)
    return [re.sub(r'//.*', '', line) for line in text.split('\n')]

bad = []
files = sorted(glob.glob('examples/**/*.ino', recursive=True)) + \
        sorted(glob.glob('src/**/*.h', recursive=True)) + \
        sorted(glob.glob('src/**/*.cpp', recursive=True))
for path in files:
    with open(path, encoding='utf-8') as f:
        lines = code_only(f.read())
    for number, line in enumerate(lines, 1):
        if re.search(r'(?<![A-Za-z0-9_])delay\s*\(', line):
            bad.append('%s:%d: delay()' % (path, number))
        if re.search(r'(?<![A-Za-z0-9_])delayMicroseconds\s*\(', line) and \
                not path.startswith('src/modbus/transport/'):
            bad.append('%s:%d: delayMicroseconds() outside the transports' % (path, number))
for b in bad:
    print('  FAIL ' + b)
if bad:
    print('%d file(s) checked, %d problem(s).' % (len(files), len(bad)))
    sys.exit(1)
print('  %d file(s) checked: no delay() in the examples or in the library.' % len(files))
PY
