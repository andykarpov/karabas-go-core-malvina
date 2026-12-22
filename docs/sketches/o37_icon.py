#!/usr/bin/env python3
"""O37: icon variants for Burrow (a stylised G + a globe), user 2026-12-22. Writes o37-icon.png (sheet) and icon_<v>.png."""
import math, os, sys
from PIL import Image, ImageDraw, ImageFont

S = 4                      # supersampling
N = 48 * S
OUT = os.path.dirname(os.path.abspath(__file__))
BLUE, BLUE_D, BLUE_L = (46, 110, 200), (24, 64, 140), (120, 175, 235)
ORANGE, ORANGE_D = (240, 140, 40), (180, 90, 20)
WHITE = (255, 255, 255)


def globe(d, cx, cy, r, fill=BLUE, line=BLUE_L, w=None):
    w = w or max(2, S)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill)
    for k in (-0.5, 0, 0.5):                       # parallels
        y = cy + k * r
        h = r * math.sqrt(1 - k * k)
        d.line((cx - h, y, cx + h, y), fill=line, width=w)
    d.line((cx, cy - r, cx, cy + r), fill=line, width=w)
    for e in (0.45, 0.85):                         # meridians
        d.ellipse((cx - r * e, cy - r, cx + r * e, cy + r), outline=line, width=w)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=BLUE_D, width=w)


def g_mask(cx, cy, r, t):
    """a G as one shape: an arc open on the upper right, a bar into the middle, a spur down"""
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
    if t < r: d.ellipse((cx - r + t, cy - r + t, cx + r - t, cy + r - t), fill=0)
    d.polygon([(cx, cy), (cx + 2 * r, cy - 2 * r * math.tan(math.radians(42))), (cx + 2 * r, cy)], fill=0)   # the mouth
    d.rectangle((cx + 0.05 * r, cy - t * 0.5, cx + r, cy + t * 0.5), fill=255)                                # the bar
    d.rectangle((cx + r - t, cy - t * 0.5, cx + r, cy + 0.35 * r), fill=255)                                  # the spur
    return m


def g_put(im, cx, cy, r, t, col, edge, ew=1.5):
    from PIL import ImageFilter
    m = g_mask(cx, cy, r, t)
    e = m.filter(ImageFilter.MaxFilter(int(ew * S) * 2 + 1))
    im.paste(Image.new('RGBA', (N, N), edge + (255,)), (0, 0), e)
    im.paste(Image.new('RGBA', (N, N), col + (255,)), (0, 0), m)


def var_a():               # the globe inside an orange G
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    globe(d, N / 2, N / 2, 13 * S)
    g_put(im, N / 2, N / 2, 21.5 * S, 6.5 * S, ORANGE, ORANGE_D, 1)
    return im


def var_b():               # a white G on the globe
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    globe(d, N / 2, N / 2, 22 * S)
    g_put(im, N / 2, N / 2, 14 * S, 6 * S, WHITE, BLUE_D, 1.5)
    return im


def var_c():               # the globe is the G: its mouth cut out, an orange bar in it
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    cx = cy = N / 2
    r = 21.5 * S
    g = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    globe(ImageDraw.Draw(g), cx, cy, r)
    m = Image.new('L', (N, N), 255)                   # the disc less the G's mouth
    ImageDraw.Draw(m).polygon([(cx, cy), (cx + 2 * r, cy - 2 * r * math.tan(math.radians(42))), (cx + 2 * r, cy)], fill=0)
    im.paste(g, (0, 0), m)
    d.rectangle((cx + r - 7 * S, cy, cx + r, cy + 0.35 * r), fill=ORANGE_D)        # the spur
    d.rectangle((cx + r - 5.5 * S, cy, cx + r - 1.5 * S, cy + 0.35 * r - 1.5 * S), fill=ORANGE)
    t = 7 * S
    d.rectangle((cx - S, cy - t / 2, cx + r, cy + t / 2), fill=ORANGE_D)
    d.rectangle((cx + 0.5 * S, cy - t / 2 + 1.5 * S, cx + r - 1.5 * S, cy + t / 2 - 1.5 * S), fill=ORANGE)
    return im


VARS = [('А', 'а', var_a), ('Б', 'б', var_b), ('В', 'в', var_c)]


def small(im):
    return im.resize((48, 48), Image.LANCZOS)


def main():
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 20)
    W, H = 3 * 260, 330
    sheet = Image.new('RGB', (W, H), (236, 238, 244))
    d = ImageDraw.Draw(sheet)
    for i, (name, f, fn) in enumerate(VARS):
        im = small(fn())
        im.save(os.path.join(OUT, 'o37_icon_%s.png' % f))
        x = i * 260 + 20
        d.text((x, 10), 'Вариант ' + name, fill=(30, 30, 40), font=font)
        sheet.paste(im.resize((192, 192), Image.NEAREST), (x, 44), im.resize((192, 192), Image.NEAREST))
        sheet.paste(im, (x, 256), im)                                       # light
        dark = Image.new('RGB', (64, 64), (16, 26, 38))
        dark.paste(im, (8, 8), im)
        sheet.paste(dark, (x + 70, 248))                                    # the dock's dark
        sheet.paste(im.resize((24, 24), Image.LANCZOS), (x + 150, 268), im.resize((24, 24), Image.LANCZOS))
    sheet.save(os.path.join(OUT, 'o37-icon.png'))


main()
