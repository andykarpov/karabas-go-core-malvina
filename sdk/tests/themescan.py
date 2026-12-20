#!/usr/bin/env python3
"""О27: the light theme's page and text colours in the programs only through TH() (os/include/theme.h): a literal alone would
stay light in the dark theme. What stays light on purpose (pieces, cards, the terminal's palette) is listed in KEEP: file -> how
many lines.   themescan.py [--selftest]"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = re.compile(r'0xFF(F7F7F7|1E2228|6B7280|9AA1AB|D6DAE0|3A5A8F|EFEBF7)u?\b', re.I)
KEEP = {'gomoku/gomoku.c': 1, 'nardy/nardy.c': 1, 'durak/durak.c': 1, 'cards/cards.c': 1, 'term/term.c': 2}


def lines(text):
    return [k + 1 for k, l in enumerate(text.split('\n')) if PAGE.search(l) and 'TH(' not in l and not l.lstrip().startswith(('/*', '*', '//'))]


if '--selftest' in sys.argv:
    ok = lines('x = 0xFFF7F7F7u;\ny = TH(0xFF1E2228u, TD_TXT);\n/* 0xFFD6DAE0 */\n') == [1]
    sys.exit(0 if ok else 'themescan: the self-test failed')
bad = n = 0
for p in sorted(glob.glob(os.path.join(HERE, '../apps/*/*.[ch]'))):
    k = os.path.relpath(p, os.path.join(HERE, '../apps'))
    at = lines(open(p, encoding='utf-8', errors='replace').read())
    n += 1
    if len(at) != KEEP.get(k, 0):
        print('themescan: apps/%s: lines %s: a colour of the light theme without TH() (wanted %d)' % (k, at, KEEP.get(k, 0)))
        bad += 1
if bad:
    sys.exit(1)
print('themescan: %d files, the page and text colours through TH()' % n)
