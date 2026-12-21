#!/usr/bin/env python3
"""О33: the same frames of «Сапёр» (tests/b1mines: m2 lost, m4 the menu, m5 records, m6 custom size) in uk / ol / zm, side by side.
  o33_langs.py <folder with s_uk/ s_ol/ s_zm/ of the emulator's frames> <out.png>"""
import sys
from PIL import Image
d, out = sys.argv[1:3]
K = (2, 3, 4, 5, 6)
BOX = (225, 0, 575, 470)
w, h = BOX[2] - BOX[0], BOX[3] - BOX[1]
o = Image.new('RGB', (len(K) * (w + 6), 3 * (h + 6)), (255, 255, 255))
for r, l in enumerate(('uk', 'ol', 'zm')):
    for c, k in enumerate(K):
        m = Image.open(f'{d}/s_{l}/m{k}_000.png').convert('RGB')
        if k == 4:
            m = m.crop((0, 0, w, h))
        else:
            m = m.crop(BOX)
        o.paste(m, (c * (w + 6), r * (h + 6)))
o.save(out)
