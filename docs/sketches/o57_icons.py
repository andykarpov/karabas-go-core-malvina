#!/usr/bin/env python3
"""О57.10: the icons of the demos' starters, 96 x 96: sdk/apps/demos/shick.png (the S of part 8 over its nebula), tech.png (the bars and
the tunnel's rings of the tech demo). python3 docs/sketches/o57_icons.py"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
N = 384


def plate(im):
    m = Image.new('L', (N, N), 0)
    ImageDraw.Draw(m).rounded_rectangle((8, 8, N - 9, N - 9), 76, fill=255)
    im = im.convert('RGBA')
    im.putalpha(m)
    return im.resize((96, 96), Image.LANCZOS)


y, x = np.mgrid[0:N, 0:N] / N
a = np.stack([70 + 150 * np.exp(-((x - .75) ** 2 + (y - .1) ** 2) * 5) + 30 * (1 - y), 30 + 90 * np.exp(-((x - .2) ** 2 + (y - .95) ** 2) * 5), 120 + 90 * np.exp(-((x - .4) ** 2 + (y - .8) ** 2) * 4)], 2)
im = Image.fromarray(a.clip(0, 255).astype(np.uint8))
f = ImageFont.truetype('/usr/share/fonts/truetype/lato/Lato-Black.ttf', 330)
d = ImageDraw.Draw(im)
for k in range(22, 0, -1):
    d.text((N / 2, N / 2 - 6 + k), 'S', font=f, anchor='mm', fill=(38 + k, 26 + k, 96 + 2 * k), stroke_width=12, stroke_fill=(38 + k, 26 + k, 96 + 2 * k))
d.text((N / 2, N / 2 - 6), 'S', font=f, anchor='mm', fill='white', stroke_width=12, stroke_fill='white')
m = Image.new('L', (N, N), 0)
ImageDraw.Draw(m).text((N / 2, N / 2 - 6), 'S', font=f, anchor='mm', fill=255)
st = [np.array(c) for c in ((255, 255, 255), (143, 224, 255), (58, 106, 255), (192, 74, 255))]
g = np.zeros((N, N, 3))
for j in range(N):
    p = min(max((j - 66) / 250, 0), .999) * 3
    g[j] = st[int(p)] * (1 - p % 1) + st[int(p) + 1] * (p % 1)
im.paste(Image.fromarray(g.astype(np.uint8)), (0, 0), m)
for (cx, cy, r) in ((318, 74, 40), (70, 300, 26)):
    d.polygon([(cx, cy - r), (cx + 5, cy - 5), (cx + r, cy), (cx + 5, cy + 5), (cx, cy + r), (cx - 5, cy + 5), (cx - r, cy), (cx - 5, cy - 5)], fill='white')
plate(im).save(os.path.join(R, 'sdk/apps/demos/shick.png'))
a = np.zeros((N, N, 3)) + (12, 10, 34)
for k, c in enumerate(((255, 70, 90), (255, 170, 50), (250, 235, 90), (80, 220, 120), (70, 160, 255), (170, 90, 255))):
    c0 = 70 + 48 * k + 26 * np.sin(x * 5.2 + k * .55)
    w = np.clip(1 - np.abs(y * N - c0) / 23, 0, 1)[..., None]
    a = a * (1 - np.minimum(w * 3, 1)) + (np.array(c) * (.35 + .65 * w) + 90 * w ** 4) * np.minimum(w * 3, 1)
plate(Image.fromarray(a.clip(0, 255).astype(np.uint8))).save(os.path.join(R, 'sdk/apps/demos/tech.png'))
