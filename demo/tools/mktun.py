#!/usr/bin/env python3
"""The tunnel's map, a quarter of it, every 8th pixel -> art/tunnel.c: the depth (K / r) and the angle (64 cells a turn),
both in 1 / 256 of a cell. gen.c puts the pixels between them. Usage: mktun.py out.c"""
import math, sys
W, H, K = 61, 46, 4800.0
D, A = [], []
for gy in range(H):
    for gx in range(W):
        x, y = gx * 8, gy * 8                   # from the centre, between its four pixels
        D.append(min(65280, round(K / max(math.hypot(x, y), 1) * 256)))
        A.append(round(math.atan2(y, x) * 32 / math.pi * 256))
with open(sys.argv[1], 'w') as f:
    f.write('/* made by tools/mktun.py: do not edit */\n#include <stdint.h>\n')
    for n, v in (('tun_d', D), ('tun_a', A)):
        f.write('const uint16_t %s[%d * %d] = {\n' % (n, H, W))
        for i in range(0, len(v), 16): f.write(','.join(map(str, v[i:i + 16])) + ',\n')
        f.write('};\n')
