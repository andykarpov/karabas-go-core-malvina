#!/usr/bin/env python3
"""О10.2 o10basic: the PC's reference of a dialogue without the echo of its input lines. On the PC the test's
system layer (tests/o10lang/sys_host.c) shows each line it reads after the prompt; basic.mvx on the machine does
not (the terminal echoes, a pipe shows nothing). An input line is looked for after a prompt ("> " or "... ") from
where the last one was found; a line read otherwise (INPUT) is not there and is skipped.
   noecho.py <input> <reference> <out>"""
import sys
inp, ref, out = sys.argv[1:4]
r = open(ref, encoding='utf-8', errors='surrogateescape').read()
pos = 0
for line in open(inp, encoding='utf-8', errors='surrogateescape').read().split('\n'):
    best = None
    for p in ('> ', '... '):
        i = r.find(p + line + '\n', pos)
        if i >= 0 and (best is None or i < best[0]):
            best = (i, p)
    if best is None:
        continue
    i, p = best
    r = r[:i + len(p)] + r[i + len(p) + len(line) + 1:]
    pos = i + len(p)
open(out, 'w', encoding='utf-8', errors='surrogateescape').write(r)
