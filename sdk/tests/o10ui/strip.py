#!/usr/bin/env python3
"""О10.3 o10ui: a sketch program (docs/sketches/o10-basic) without its drawing and sound (О10.4): their statements
become REM, RGB() / HSV() 0 - the rest as approved.   strip.py <in.bas> <out.bas>"""
import re
import sys

DRAW = re.compile(r'^(\s*)(?:IF [^\n]*THEN\s+)?(CLS|BOX|CIRCLE|TEXT|PSET|IMAGE|BEEP|PLAY|LINE(?!\s+INPUT))\b.*$', re.I)
out = []
for line in open(sys.argv[1], encoding='utf-8'):
    line = line.rstrip('\n')
    m = DRAW.match(line)
    if m:
        line = m.group(1) + "REM " + line.strip()
    line = re.sub(r'\b(RGB|HSV)\([^()]*\)', '0', line)
    out.append(line)
open(sys.argv[2], 'w', encoding='utf-8').write('\n'.join(out) + '\n')
