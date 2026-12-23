#!/usr/bin/env python3
"""О49: the icon of «BBS» (48 x 48): a PC's monitor with ANSI blocks and a modem under it, its lights on. Writes sdk/apps/bbs/icon.png."""
import os
from PIL import Image, ImageDraw

K = 8
im = Image.new('RGBA', (48 * K, 48 * K), (0, 0, 0, 0))
d = ImageDraw.Draw(im)


def r(x0, y0, x1, y1, c, rad=0):
    d.rounded_rectangle((x0 * K, y0 * K, x1 * K - 1, y1 * K - 1), radius=rad * K, fill=c)


r(4, 3, 44, 34, (92, 98, 110), 4)
r(5, 4, 43, 33, (206, 210, 218), 3)
r(8, 7, 40, 30, (10, 12, 30), 1.5)
C = {'c': (85, 255, 255), 't': (0, 170, 170), 'b': (85, 85, 255), 'y': (255, 255, 85), 'w': (235, 235, 235), 'm': (255, 85, 255)}
for y, row in enumerate(('cc..ccc.', 'cc..cc.c', 'tttttt.t', 'bb..bbb.')):         # a wave of blocks
    for x, c in enumerate(row):
        if c != '.':
            r(11 + 3 * x + (0 if x < 4 else 2), 9 + 3 * y, 14 + 3 * x + (0 if x < 4 else 2), 12 + 3 * y, C[c])
r(11, 24, 13, 26, C['y'])
r(15, 24, 27, 26, C['w'])
r(29, 24, 32, 26, C['m'])
r(3, 36, 45, 45, (52, 58, 70), 2)
r(4, 37, 44, 44, (76, 84, 100), 1.5)
for k, c in enumerate(((255, 70, 60), (255, 70, 60), (120, 40, 40), (90, 230, 110))):
    r(8 + 6 * k, 39.5, 11 + 6 * k, 41.5, c, 0.6)
r(34, 39.5, 41, 41.5, (40, 44, 54), 0.6)
im.resize((48, 48), Image.LANCZOS).save(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../sdk/apps/bbs/icon.png'))
