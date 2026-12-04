#!/usr/bin/env python3
"""О2: what the board's console delivered of dbgrate.c: per phase, the 32-byte lines that came whole.
usage: analyze.py log.txt"""
import re, sys
from collections import defaultdict
data = open(sys.argv[1], 'rb').read().decode('latin-1')
ok, total = defaultdict(int), {}
for m in re.finditer(r'P([0-9a-f]{4}) L([0-9a-f]{5}) ([0-9a-f]{8})\.{10}\n', data):
    ph, n, c = int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16)
    if c == ((ph * 2654435761) ^ (n * 40503)) & 0xFFFFFFFF: ok[ph] += 1
def name(ph):
    if ph >> 12 == 1: return f'paced {ph & 0xFFF} B/ms' if ph & 0xFFF else 'unpaced'
    return f'bursts of {ph & 0xF00} B, gap {ph & 0xFF} ms'
want = {0x1000 | p: 512 for p in (16, 32, 64, 128, 256, 512, 0)}
for b in (256, 512, 1024):
    for g in (1, 2, 5, 10, 20, 50): want[0x2000 | b >> 8 << 8 | g] = 16 * b // 32
print('BEGIN' if 'DBGRATE BEGIN' in data else 'no BEGIN', '/', 'END' if 'DBGRATE END' in data else 'no END')
for ph, w in want.items():
    print(f'{name(ph):32} {ok[ph]:5} / {w:5} lines whole' + ('' if ok[ph] == w else f'   LOST {w - ok[ph]}'))
