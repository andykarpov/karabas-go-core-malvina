#!/usr/bin/env python3
"""Every mutant line of tests/*/run.sh against the os source as it is: its sed script must change it.
   python3 tests/mutscan.py  (from sdk/): prints the lines that change nothing, exit 1 if any"""
import glob
import os
import shlex
import subprocess
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
OS = os.path.join(HERE, '..', 'os')
bad = n = other = 0
for run in sorted(glob.glob(os.path.join(HERE, '*', 'run.sh'))):
    for ln in open(run, encoding='utf-8'):
        if not ln.startswith('mutant '):
            continue
        p = shlex.split(ln)
        src = os.path.join(OS, p[2]) if len(p) == 4 else ''
        if not os.path.isfile(src):
            other += 1                  # another run.sh's form of the line
            continue
        old = open(src, 'rb').read()
        new = subprocess.run(['sed', p[3], src], capture_output=True).stdout
        n += 1
        if new == old:
            print('NOMATCH %s: %s' % (os.path.relpath(run, HERE), p[1]))
            bad += 1
print('mutscan: %d mutants, %d change nothing (%d lines of another form not read)' % (n, bad, other))
sys.exit(1 if bad else 0)
