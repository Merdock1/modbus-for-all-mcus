#!/usr/bin/env bash
# Checks that the code in docs/GETTING_STARTED.md (and its Spanish copy) is the code of the
# examples it describes, so the guide cannot drift away from what compiles.
#
#   <!-- sketch: examples/FirstRtuSlave/FirstRtuSlave.ino -->
#   ```cpp
#   ...the whole file...
#   ```
#
# The fenced block right after a "sketch:" marker must be identical to that file.  Every
# other ```cpp block of the guide must appear, line for line and in one piece, inside one
# of the sketches the same guide names: a step may show part of a sketch, never code the
# sketch does not have.
#
# Exit code: 0 when everything matches, 1 when something does not.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 1

python3 - docs/GETTING_STARTED.md docs/es/GETTING_STARTED.md <<'PY'
import os
import re
import sys

failures = []
checked_blocks = 0
checked_sketches = 0
for guide in sys.argv[1:]:
    if not os.path.isfile(guide):
        failures.append('%s: missing' % guide)
        continue
    lines = open(guide, encoding='utf-8').read().split('\n')
    sketches = {}
    blocks = []          # (line number, marker path or None, text)
    i = 0
    pending = None
    while i < len(lines):
        m = re.match(r'\s*<!--\s*sketch:\s*(\S+)\s*-->\s*$', lines[i])
        if m:
            pending = m.group(1)
            i += 1
            continue
        if lines[i].startswith('```cpp'):
            start = i + 1
            j = start
            while j < len(lines) and not lines[j].startswith('```'):
                j += 1
            blocks.append((start, pending, '\n'.join(lines[start:j])))
            pending = None
            i = j + 1
            continue
        if lines[i].startswith('#'):
            pending = None           # a marker never reaches past the next heading
        i += 1
    for start, path, text in blocks:
        if path is None:
            continue
        checked_sketches += 1
        if not os.path.isfile(path):
            failures.append('%s:%d: %s does not exist' % (guide, start, path))
            continue
        real = open(path, encoding='utf-8').read().rstrip('\n')
        sketches[path] = real
        if text.rstrip('\n') != real:
            a, b = text.rstrip('\n').split('\n'), real.split('\n')
            k = next((n for n in range(min(len(a), len(b))) if a[n] != b[n]), min(len(a), len(b)))
            failures.append('%s:%d: the block differs from %s at its line %d'
                            % (guide, start, path, k + 1))
    for start, path, text in blocks:
        if path is not None:
            continue
        checked_blocks += 1
        want = text.rstrip('\n')
        if not any(want in real for real in sketches.values()):
            failures.append('%s:%d: this code is not part of any sketch the guide names'
                            % (guide, start))

for f in failures:
    print('  FAIL %s' % f)
if failures:
    sys.exit(1)
print('  guide: %d whole sketches identical to their files, %d excerpts found in them.'
      % (checked_sketches, checked_blocks))
PY
