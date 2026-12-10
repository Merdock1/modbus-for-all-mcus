#!/usr/bin/env bash
# Checks that every relative link in the documentation points at something that exists.
#
# The Spanish guide was written in docs/es/ and linked to ../examples/..., which resolves to
# docs/examples/ and exists nowhere.  A broken link in a migration guide is worse than no link,
# so this runs over every Markdown file under docs/ and every README under examples/.
#
# Absolute URLs (http, https, mailto) and pure anchors (#foo) are ignored.  The anchor part of
# a link is dropped before resolving, since checking headings is a different job.
#
# Exit code: 0 when every link resolves, 1 when one does not.
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 2
DOCS="${DOCS_ROOT:-docs examples}"

python3 - $DOCS <<'PY'
import os
import re
import sys

roots = sys.argv[1:]
link = re.compile(r'\[[^\]]*\]\(([^)]+)\)')
bad = []
checked = 0

for root in roots:
    for base, _, files in os.walk(root):
        for name in files:
            if not name.endswith('.md'):
                continue
            path = os.path.join(base, name)
            for number, line in enumerate(open(path, encoding='utf-8'), 1):
                for target in link.findall(line):
                    target = target.strip()
                    if target.startswith(('http://', 'https://', 'mailto:', '#')):
                        continue
                    if target.startswith('{{'):        # template, not a link
                        continue
                    clean = target.split('#', 1)[0]
                    if not clean:
                        continue
                    checked += 1
                    resolved = os.path.normpath(os.path.join(base, clean))
                    if not os.path.exists(resolved):
                        bad.append('%s:%d: %s -> %s' % (path, number, target, resolved))

for line in bad:
    print('  FAIL %s' % line)
if bad:
    print('%d link(s) checked, %d broken.' % (checked, len(bad)))
    sys.exit(1)
print('  %d relative link(s) checked, all of them resolve.' % checked)
PY
