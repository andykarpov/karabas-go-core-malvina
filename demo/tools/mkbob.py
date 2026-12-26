#!/usr/bin/env python3
"""Part 4's pictures -> art/bob.c: the ball (a shade 1..31 a pixel, 0 = nothing), the sine, the counter's letters
(4 bits a pixel). Usage: mkbob.py out.c   (Liberation Sans Bold, OFL; the output is committed)"""
import math, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
BOLD = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
N, R = 32, 15.6
L = np.array([-0.48, -0.60, 0.64]); L /= np.linalg.norm(L)
ball = []
for y in range(N):
    for x in range(N):
        u, v = (x - 15.5) / R, (y - 15.5) / R
        r = math.hypot(u, v)
        if r > 1: ball.append(0); continue
        n = np.array([u, v, math.sqrt(1 - r * r)])
        d = max(0, float(n @ L)); h = max(0, 2 * float(n @ L) * n[2] - L[2])
        s = 4 + 18 * d + 12 * h ** 14                    # the dark side, the light, the highlight
        if r > 0.9: s *= 1 - (r - 0.9) * 7               # a dark edge: the balls part from each other
        ball.append(int(min(31, max(1, round(s)))))
BAR = 44
LABELS = ['БОБОВ В ДВИЖЕНИИ', 'РИСУЕТСЯ ЗА КАДР', 'СЕКРЕТ: ВОСЕМЬ ЭКРАНОВ ПО КРУГУ, БОБЫ СТОЯТ',
          'BOBS IN MOTION', 'DRAWN PER FRAME', 'THE SECRET: EIGHT SCREENS IN A CIRCLE, THE BOBS STAND STILL']   # Russian, English
def strip(t, size, w=None):
    f = ImageFont.truetype(BOLD, size)
    w = w or (int(f.getlength(t)) + 5) // 4 * 4
    m = Image.new('L', (w, BAR), 0)
    ImageDraw.Draw(m).text((w / 2, 31), t, font=f, fill=255, anchor='ms')
    return (np.asarray(m, int) + 8) // 17
with open(sys.argv[1], 'w') as f:
    f.write('/* made by tools/mkbob.py: do not edit */\n#include <stdint.h>\n')
    def arr(t, name, d):
        f.write('const %s %s[%d] = {\n' % (t, name, len(d)))
        for i in range(0, len(d), 32): f.write(','.join(str(int(v)) for v in d[i:i + 32]) + ',\n')
        f.write('};\n')
    arr('uint8_t', 'bob_ball', ball)
    arr('int16_t', 'bob_sin', [round(16384 * math.sin(i * math.pi / 512)) for i in range(1024)])
    pack = lambda s: list((s[:, 0::2] << 4 | s[:, 1::2]).flatten())
    st = [strip(t, 22) for t in LABELS]
    print('labels', [s.shape[1] for s in st])
    for k, s in enumerate(st): assert s.shape[1] <= (272, 260, 780)[k % 3], (LABELS[k], s.shape)     # bobs.c: the numbers stand at 300 and 700
    arr('uint16_t', 'bob_lw', [s.shape[1] for s in st])
    arr('uint8_t', 'bob_text', sum((pack(s) for s in st), []))
    arr('uint8_t', 'bob_digit', sum((pack(strip(c, 32, 20)) for c in '0123456789'), []))
