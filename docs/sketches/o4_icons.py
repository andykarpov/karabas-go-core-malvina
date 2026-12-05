#!/usr/bin/env python3
"""О4.7, correction 52: two program icons for the tests (and for approval with the Alt+Tab frame): "Рисовалка"
(a palette and a brush) and "Часы" (a clock face), in the look of the desktop's icons (o4_desk.py: drawn 8 times
larger, scaled down). Committed as 48 x 48 PNGs; mkmvx2.py --icon makes the 40 x 40 from them.

    python3 docs/sketches/o4_icons.py  ->  sdk/tests/o4tab/paint.png, clock.png, docs/sketches/o4-icons.png
"""
import os
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'sdk', 'tests', 'o4tab')
S = 8
N = 48


def big():
    im = Image.new('RGBA', (N * S, N * S), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def sc(v):
    return [c * S for c in v]


def paint():
    im, d = big()
    # the palette: a rounded cream board with a thumb hole and six paints
    d.rounded_rectangle(sc((4, 9, 44, 41)), radius=14 * S, fill=(236, 214, 170, 255), outline=(150, 118, 70, 255), width=S)
    d.ellipse(sc((30, 28, 37, 35)), fill=(0, 0, 0, 0), outline=(150, 118, 70, 255), width=S)
    for (x, y), c in zip(((10, 15), (18, 12), (27, 13), (35, 17), (10, 24), (16, 32)),
                         ((214, 60, 50), (240, 180, 40), (70, 160, 80), (60, 110, 200), (150, 80, 170), (40, 40, 48))):
        d.ellipse(sc((x, y, x + 6, y + 6)), fill=c + (255,))
    # the brush across it
    d.line(sc((22, 40)) + sc((43, 8)), fill=(120, 80, 40, 255), width=4 * S)
    d.polygon([tuple(sc(p)) for p in ((19, 39), (24, 42), (17, 46), (15, 45))], fill=(50, 50, 58, 255))
    return im.resize((N, N), Image.LANCZOS)


def clock():
    im, d = big()
    d.ellipse(sc((4, 4, 44, 44)), fill=(60, 110, 200, 255))
    d.ellipse(sc((8, 8, 40, 40)), fill=(250, 250, 252, 255))
    for k in range(12):
        import math
        a = k * math.pi / 6
        r0, r1 = (12.5, 15) if k % 3 else (11, 15)
        d.line(sc((24 + r0 * math.sin(a), 24 - r0 * math.cos(a))) + sc((24 + r1 * math.sin(a), 24 - r1 * math.cos(a))),
               fill=(70, 76, 86, 255), width=S + (S if k % 3 == 0 else 0))
    d.line(sc((24, 24)) + sc((24, 13)), fill=(40, 44, 52, 255), width=2 * S)      # the minute hand at 12
    d.line(sc((24, 24)) + sc((31, 28)), fill=(40, 44, 52, 255), width=3 * S)      # the hour hand at 4
    d.ellipse(sc((22, 22, 26, 26)), fill=(214, 60, 50, 255))
    return im.resize((N, N), Image.LANCZOS)


def main():
    icons = (('paint', paint()), ('clock', clock()))
    for n, im in icons:
        im.save(os.path.join(OUT, n + '.png'))
    sheet = Image.new('RGB', (2 * (N * 4 + 20) + 20 + 2 * (40 * 4 + 20), N * 4 + 40), (60, 66, 76))
    x = 10
    for n, im in icons:
        sheet.paste(im.resize((N * 4, N * 4), Image.NEAREST), (x, 20), im.resize((N * 4, N * 4), Image.NEAREST))
        x += N * 4 + 20
    for n, im in icons:
        s = im.resize((40, 40), Image.LANCZOS).resize((160, 160), Image.NEAREST)
        sheet.paste(s, (x, 20 + 32), s)
        x += 180
    sheet.save(os.path.join(HERE, 'o4-icons.png'))


if __name__ == '__main__':
    main()
