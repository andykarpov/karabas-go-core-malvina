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
want, deps = set(tests), {}
for ln in db.split('\n'):
    if ':' not in ln or ln.startswith(('#', '\t')) or '=' in ln.split(':', 1)[0]:
        continue
    name, rest = ln.split(':', 1)
    if name in want and not rest.startswith(('=', ':')) and name not in deps:
        # files only: a phony one (o2test, linktest, all) runs inside the test's own make, under skiprun.py
        deps[name] = [d for d in rest.split('|')[0].split() if '/' in d or os.path.isfile(d)]
missing = want - set(deps)
if missing:
    sys.exit('checkdeps: no rule for %s' % ' '.join(sorted(missing)))
with open(out + '.tmp', 'w') as f:
    f.write('# made by tests/checkdeps.py from the Makefile (О9.8)\n')
    for t in tests:
        f.write('run-%s: %s\n' % (t, ' '.join(deps[t])))
os.replace(out + '.tmp', out)
