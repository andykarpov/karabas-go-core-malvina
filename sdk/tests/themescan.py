#!/usr/bin/env python3
"""О27: the light theme's page and text colours in the programs only through TH() (os/include/theme.h): a literal alone would
stay light in the dark theme. What stays light on purpose (pieces, cards, the terminal's palette) is listed in KEEP: file -> how
many lines. The look is each file's own (theme.h: static): a .c that draws in these colours asks for it itself (О45: gameui.c did
not, the net dialogs stayed light).   themescan.py [--selftest]"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = re.compile(r'0xFF(F7F7F7|1E2228|6B7280|9AA1AB|D6DAE0|3A5A8F|EFEBF7)u?\b', re.I)
KEEP = {'gomoku/gomoku.c': 1, 'nardy/nardy.c': 1, 'durak/durak.c': 1, 'cards/cards.c': 1, 'term/term.c': 2}


def lines(text):
    return [k + 1 for k, l in enumerate(text.split('\n')) if PAGE.search(l) and 'TH(' not in l and not l.lstrip().startswith(('/*', '*', '//'))]


def unasked(text):
    """TH() or TD_ colours (GU_*: gameui.h's, TH() too), and never th_take() / th_new()"""
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return bool(re.search(r'\bTH\(|\bTD_[A-Z]|\bGU_(PAGE|TXT|DIM|HIT)\b', text)) and not re.search(r'\bth_(take|new)\(', text)


if '--selftest' in sys.argv:
    ok = lines('x = 0xFFF7F7F7u;\ny = TH(0xFF1E2228u, TD_TXT);\n/* 0xFFD6DAE0 */\n') == [1]
    ok = ok and unasked('fill(GU_PAGE); /* th_take() */') and not unasked('th_take(); fill(GU_PAGE);') and not unasked('int x;')
    sys.exit(0 if ok else 'themescan: the self-test failed')
bad = n = 0
for p in sorted(glob.glob(os.path.join(HERE, '../apps/*/*.[ch]'))):
    k = os.path.relpath(p, os.path.join(HERE, '../apps'))
    text = open(p, encoding='utf-8', errors='replace').read()
    at = lines(text)
    n += 1
    if p.endswith('.c') and unasked(text):
        print("themescan: apps/%s: the theme's colours without th_take(): always light" % k)
        bad += 1
    if len(at) != KEEP.get(k, 0):
        print('themescan: apps/%s: lines %s: a colour of the light theme without TH() (wanted %d)' % (k, at, KEEP.get(k, 0)))
        bad += 1
if bad:
    sys.exit(1)
print('themescan: %d files, the page and text colours through TH()' % n)
