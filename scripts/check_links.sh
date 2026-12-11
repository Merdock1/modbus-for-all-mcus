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

# --- second pass: repository paths written between backticks ---------------------------
# A page that says `docs/API.md` is making the same promise as a link.  Only strings that
# look like a repository path are checked: a known top-level directory, or a name with a
# slash and one of the extensions this repository uses.  A bare `CHANGELOG.md` is skipped
# on purpose, because the same text appears inside quoted output of other tools.
ROOTS = ('docs/', 'examples/', 'src/', 'test/', 'scripts/', '.github/')
EXTENSIONS = ('.md', '.ino', '.sh', '.py', '.cpp', '.h', '.hpp', '.txt', '.yml', '.yaml',
              '.json', '.crt', '.pem', '.pdf')
backtick = re.compile(r'`([^`\s]+)`')

def is_repo_path(text):
    if text.startswith(('http://', 'https://')):
        return False
    if ' ' in text or '(' in text or '=' in text:
        return False
    if text.startswith(ROOTS):
        return True
    return '/' in text and text.endswith(EXTENSIONS)

for root in roots:
    for base, _, files in os.walk(root):
        for name in files:
            if not name.endswith('.md'):
                continue
            path = os.path.join(base, name)
            for number, line in enumerate(open(path, encoding='utf-8'), 1):
                for candidate in backtick.findall(line):
                    if not is_repo_path(candidate):
                        continue
                    checked += 1
                    # Three ways a backtick path is written in these pages, and each one
                    # means something different:
                    #   docs/x.md          from the repository root
                    #   ../TLS.md          from the file that says it
                    #   modbus/Modbus.h    an include path, which lives under src/
                    if candidate.startswith(ROOTS):
                        candidates = [candidate]
                    elif candidate.startswith(('../', './')):
                        candidates = [os.path.join(base, candidate)]
                    else:
                        candidates = [os.path.join('src', candidate), os.path.join(base, candidate),
                                      candidate]
                    resolved = [os.path.normpath(c) for c in candidates]
                    if not any(os.path.exists(r) for r in resolved):
                        bad.append('%s:%d: `%s` -> %s' % (path, number, candidate, resolved[0]))

for line in bad:
    print('  FAIL %s' % line)
if bad:
    print('%d link(s) checked, %d broken.' % (checked, len(bad)))
    sys.exit(1)
print('  %d relative link(s) checked, all of them resolve.' % checked)
PY
