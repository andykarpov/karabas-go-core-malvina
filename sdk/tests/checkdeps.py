#!/usr/bin/env python3
"""О9.8: make check's tests as run-<test> targets with the prerequisites of <test> (make's own database), so one
make builds every product first (once, no two tests building the same file) and tests/skiprun.py sees them made.
   checkdeps.py <out.mk> <make> <test...>"""
import os
import subprocess
import sys

out, make, tests = sys.argv[1], sys.argv[2], sys.argv[3:]
# -p prints the whole database for any goal: an empty one (the tests as goals: -q still runs their $(MAKE) lines)
db = subprocess.run([make, '-pq', 'CHECK_DEPS_GEN=1', 'checkdeps-none'], capture_output=True, text=True).stdout
rules, phony = {}, set()
for ln in db.split('\n'):
    if ':' not in ln or ln.startswith(('#', '\t')) or '=' in ln.split(':', 1)[0]:
        continue
    name, rest = ln.split(':', 1)
    if rest.startswith(('=', ':')):
        continue
    if name == '.PHONY':
        phony.update(rest.split())
    elif name not in rules:
        rules[name] = rest.split('|')[0].split()


def files(t, seen):
    """a target's file prerequisites; a phony one (o2test, linktest, all) by its own, so its products are made
    before skiprun.py looks (the phony test itself runs again inside the test's own make)"""
    out = []
    for d in rules.get(t, []):
        if d in phony:
            if d not in seen:
                seen.add(d)
                out += files(d, seen)
        else:
            out.append(d)
    return out


want = set(tests)
deps = {t: list(dict.fromkeys(files(t, set()))) for t in tests if t in rules}
missing = want - set(deps)
if missing:
    sys.exit('checkdeps: no rule for %s' % ' '.join(sorted(missing)))
with open(out + '.tmp', 'w') as f:
    f.write('# made by tests/checkdeps.py from the Makefile (О9.8)\n')
    for t in tests:
        f.write('run-%s: %s\n' % (t, ' '.join(deps[t])))
os.replace(out + '.tmp', out)
