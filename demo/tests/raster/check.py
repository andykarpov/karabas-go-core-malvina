#!/usr/bin/env python3
"""Д0: the frame of raster.mvx against its formula. Usage: check.py frame.png; exit 1 on a wrong pixel."""
import sys
from PIL import Image
def tri(v):
    v &= 511
    return v if v < 256 else 511 - v
im = Image.open(sys.argv[1]).convert('RGB'); p = im.load()
bad = {}
for y in range(600):
    for x in range(800):
        c = x // 40
        if p[x, y] != (tri(y*2 + c*24), tri(y + c*51 + 99), tri(300 - y*3 + c*13)):
            bad.setdefault(y, []).append(x)
n = sum(map(len, bad.values()))
print('raster: %d wrong pixels on %d lines, %d colours%s' % (n, len(bad), len(im.getcolors(1 << 20)), '' if not bad else '; first: line %d x %d..%d' % (min(bad), min(bad[min(bad)]), max(bad[min(bad)]))))
sys.exit(1 if bad else 0)
