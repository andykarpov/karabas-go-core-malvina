#!/usr/bin/env python3
"""О4.5 sketch for approval: the mouse cursors (sprite 0, 32x32 ARGB4444, docs/HW.md).

Each shape is drawn 8 times larger, scaled down to 32x32 (smooth edges) and cut to ARGB4444 as the
sprite will hold it; the screen mixes it as the hardware does (mix by the pixel's alpha a4*17).
Style A (chosen 2026-12-05): light with a dark outline, one pixel all round, and a soft shadow
(offset 1, 2, as the window shadow falls: right and down). The red dot is the hot spot.

    python3 docs/sketches/o4_cursor.py  ->  docs/sketches/o4-cursors.png
    python3 docs/sketches/o4_cursor.py --c sdk/os/wm/cursors.h  ->  the sprites for wm (committed)
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

S = 8                      # supersampling
N = 32


def P(pts):
    return [(x * S, y * S) for x, y in pts]


def arrow(d, fill, line):
    pts = [(1.5, 1.5), (1.5, 20), (6, 16), (9.3, 23.5), (11.8, 22.4), (8.8, 15.2), (14.5, 15.2)]
    d.polygon(P(pts), fill=fill)


def text(d, fill, line):
    d.rectangle(P([(15.1, 5), (16.9, 27)]), fill=fill)
    d.rectangle(P([(11, 4.1), (21, 5.9)]), fill=fill)
    d.rectangle(P([(11, 26.1), (21, 27.9)]), fill=fill)


def wait(d, fill, line):
    pts = [(8, 3), (24, 3), (24, 7), (17.5, 16), (24, 25), (24, 29), (8, 29), (8, 25), (14.5, 16), (8, 7)]
    d.polygon(P(pts), fill=fill)
    d.polygon(P([(11, 8), (21, 8), (16, 14)]), fill=line)          # sand, top
    d.polygon(P([(16, 20.5), (21, 26), (11, 26)]), fill=line)      # sand, bottom
    d.rectangle(P([(6.5, 2.2), (25.5, 3.4)]), fill=line)           # the caps: one pixel
    d.rectangle(P([(6.5, 28.6), (25.5, 29.8)]), fill=line)


def hand(d, fill, line):
    w = int(0.75 * S)                  # the lines between the fingers; the outline outside is the common one
    d.rounded_rectangle(P([(10, 2), (14.6, 19)]), radius=2.3 * S, fill=fill, outline=line, width=w)   # the finger
    for x0, y0 in ((14.2, 11.5), (18.2, 12.5), (22.2, 14)):
        d.rounded_rectangle(P([(x0, y0), (x0 + 4.4, 21)]), radius=2.1 * S, fill=fill, outline=line, width=w)
    d.rounded_rectangle(P([(6, 15), (11, 22)]), radius=2.2 * S, fill=fill, outline=line, width=w)       # the thumb
    d.rounded_rectangle(P([(8, 18), (26.6, 29.5)]), radius=4 * S, fill=fill, outline=line, width=w)     # the palm
    d.rectangle(P([(11.2, 17.5), (25.5, 21.5)]), fill=fill)


def arrows4(d, fill, line, h=True, v=True):
    c = 16
    shapes = []
    if h:
        shapes += [[(2, c), (8, c - 6), (8, c - 2), (24, c - 2), (24, c - 6), (30, c), (24, c + 6), (24, c + 2), (8, c + 2), (8, c + 6)]]
    if v:
        shapes += [[(c, 2), (c + 6, 8), (c + 2, 8), (c + 2, 24), (c + 6, 24), (c, 30), (c - 6, 24), (c - 2, 24), (c - 2, 8), (c - 6, 8)]]
    for s in shapes:
        d.polygon(P(s), fill=fill)


def diag(d, fill, line, sgn):
    """SIZE_H turned by 45 degrees (sgn 1: top-left to bottom-right), a little shorter to stay inside 32"""
    import math
    c, k = 16, 0.86
    pts = [(2, c), (8, c - 6), (8, c - 2), (24, c - 2), (24, c - 6), (30, c), (24, c + 6), (24, c + 2), (8, c + 2), (8, c + 6)]
    a = math.radians(45 * sgn)
    rot = [(c + k * ((x - c) * math.cos(a) - (y - c) * math.sin(a)), c + k * ((x - c) * math.sin(a) + (y - c) * math.cos(a))) for x, y in pts]
    d.polygon(P(rot), fill=fill)


def start(d, fill, line):
    """О29 (approved 2026-12-20): the arrow with WAIT's hourglass at half its size below right of it (wm's own, not the API's)"""
    arrow(d, fill, line)
    k, ox, oy = 0.5, 15.5, 13.5
    t = lambda p: [((ox + k * (x - 8)) * S, (oy + k * (y - 3)) * S) for x, y in p]
    d.polygon(t([(8, 3), (24, 3), (24, 7), (17.5, 16), (24, 25), (24, 29), (8, 29), (8, 25), (14.5, 16), (8, 7)]), fill=fill)
    d.polygon(t([(11, 8), (21, 8), (16, 14)]), fill=line)
    d.polygon(t([(16, 20.5), (21, 26), (11, 26)]), fill=line)
    d.rectangle(t([(6.5, 2.2), (25.5, 3.6)])[0] + t([(6.5, 2.2), (25.5, 3.6)])[1], fill=line)
    d.rectangle(t([(6.5, 28.4), (25.5, 29.8)])[0] + t([(6.5, 28.4), (25.5, 29.8)])[1], fill=line)


SHAPES = [
    ('ARROW', 'стрелка', arrow, (1, 1)),
    ('TEXT', 'текст', text, (16, 16)),
    ('WAIT', 'ожидание', wait, (16, 16)),
    ('HAND', 'рука (ссылка)', hand, (12, 2)),
    ('MOVE', 'перемещение', lambda d, f, l: arrows4(d, f, l), (16, 16)),
    ('SIZE_H', 'размер ↔', lambda d, f, l: arrows4(d, f, l, v=False), (16, 16)),
    ('SIZE_V', 'размер ↕', lambda d, f, l: arrows4(d, f, l, h=False), (16, 16)),
    ('SIZE_D1', 'размер ↖↘', lambda d, f, l: diag(d, f, l, 1), (16, 16)),
    ('SIZE_D2', 'размер ↗↙', lambda d, f, l: diag(d, f, l, -1), (16, 16)),
    ('START', 'запуск (О29, только у wm)', start, (1, 1)),
]
STYLES = [('A', (255, 255, 255), (0, 0, 0))]   # B (dark, light outline) was offered too; A chosen 2026-12-05


def sprite(fn, fill, line):
    """RGBA 32x32 cut to ARGB4444 (as an int array, 8-bit values = 4-bit * 17)"""
    big = Image.new('RGBA', (N * S, N * S), (0, 0, 0, 0))
    fn(ImageDraw.Draw(big), fill + (255,), line + (255,))
    # the outline: the silhouette grown by about 1.1 pixel, in the line colour, under the shape
    grown = big.split()[3].filter(ImageFilter.MaxFilter(2 * (S * 9 // 8) + 1))
    under = Image.new('RGBA', big.size, line + (0,))
    under.putalpha(grown)
    big = Image.alpha_composite(under, big)
    a = np.asarray(big.split()[3]).astype(np.float32)
    sh = Image.fromarray(a.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.0 * S))
    sh = np.pad(np.asarray(sh).astype(np.float32), ((2 * S, 0), (S, 0)))[:N * S, :N * S] * 0.45   # shifted, not rolled round to the other edge
    rgb = np.asarray(big.convert('RGB')).astype(np.float32) * (a[..., None] / 255)
    al = a + sh * (1 - a / 255)                           # the shape over its shadow (black)
    out = np.dstack([rgb, al]).reshape(N, S, N, S, 4).mean(axis=(1, 3))
    al = out[..., 3]
    col = np.where(al[..., None] > 0, out[..., :3] / np.maximum(al, 1e-3)[..., None] * 255, 0)
    q = lambda v: np.clip(np.rint(v / 17), 0, 15).astype(np.int32) * 17
    return np.dstack([q(col), q(al)])


def show(bg, spr, x, y):
    """mix as the hardware: a256(a) of the pixel, RGB565 under it"""
    for j in range(N):
        for i in range(N):
            a = spr[j, i, 3]
            if not a or not (0 <= y + j < bg.shape[0] and 0 <= x + i < bg.shape[1]):
                continue
            k = a + (a >> 7)
            bg[y + j, x + i] = (spr[j, i, :3] * k + bg[y + j, x + i] * (256 - k)) >> 8


def q565(c):
    r, g, b = c
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return (r5 << 3 | r5 >> 2, g6 << 2 | g6 >> 4, b5 << 3 | b5 >> 2)


def emit_c(path):
    _, fill, line = STYLES[0]
    out = ['/* generated by docs/sketches/o4_cursor.py --c (the approved sketch, style A): do not edit.',
           ' * MV_CURSOR_ARROW .. SIZE_D2, then wm\'s START (О29): 32x32 ARGB4444 (a4 << 12 | r4 << 8 | g4 << 4 | b4), the hot spot. */',
           '#define CURSOR_N %d' % len(SHAPES),
           'static const uint8_t cursor_hot[CURSOR_N][2] = { %s };' % ', '.join('{ %d, %d }' % h for _, _, _, h in SHAPES),
           'static const uint16_t cursor_img[CURSOR_N][32 * 32] = {']
    for nm, _, fn, _ in SHAPES:
        q = sprite(fn, fill, line) // 17
        v = [int(q[j, i, 3]) << 12 | int(q[j, i, 0]) << 8 | int(q[j, i, 1]) << 4 | int(q[j, i, 2]) if q[j, i, 3] else 0
             for j in range(N) for i in range(N)]
        out.append('\t{ /* %s */' % nm)
        for j in range(N):
            out.append('\t\t' + ', '.join('0x%04X' % x for x in v[j * N:(j + 1) * N]) + ',')
        out.append('\t},')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
        return
    here = os.path.dirname(os.path.abspath(__file__))
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    cw, ch = 1560, 1010
    canvas = Image.new('RGB', (cw, ch), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.5 / О4.7, эскиз: курсоры мыши (спрайт 0, 32×32 ARGB4444), стиль A; добавлены диагонали SIZE_D1 / D2', font=bold, fill=(0, 0, 0))
    y0 = 44
    for sname, fill, line in STYLES:
        sprs = [sprite(fn, fill, line) for _, _, fn, _ in SHAPES]
        d.text((10, y0), 'Стиль %s: %s' % (sname, 'светлый с тёмным контуром' if sname == 'A' else 'тёмный со светлым контуром'), font=bold, fill=(0, 0, 0))
        y0 += 26
        # the screen at 1:1 (x2 so the eye sees pixels as on a monitor): a dark desktop strip and a light window
        W, H = 760, 64
        scr = np.zeros((H, W, 3), np.int32)
        scr[:, :] = q565((0x20, 0x30, 0x40))
        scr[:, 380:] = q565((240, 242, 245))
        for yy in range(10, H - 6, 9):
            scr[yy:yy + 3, 392:740] = q565((176, 184, 194))
        for k, s in enumerate(sprs):
            show(scr, s, 8 + k * 40, 16)
            show(scr, s, 390 + k * 40, 16)
        im = Image.fromarray(scr.astype(np.uint8)).resize((W * 2, H * 2), Image.NEAREST)
        canvas.paste(im, (10, y0))
        d.text((10, y0 + H * 2 + 4), 'на экране (каждый пиксель ×2): слева тёмный стол, справа светлое окно с текстом', font=font, fill=(60, 60, 60))
        y0 += H * 2 + 28
        # x5 each, on a checker (the alpha visible), the hot spot red
        Z = 5
        for k, ((nm, ru, _, hot), s) in enumerate(zip(SHAPES, sprs)):
            bgc = np.zeros((N, N, 3), np.int32)
            for j in range(N):
                for i in range(N):
                    bgc[j, i] = (200, 200, 200) if (i // 4 + j // 4) & 1 else (150, 165, 180)
            show(bgc, s, 0, 0)
            z = Image.fromarray(bgc.astype(np.uint8)).resize((N * Z, N * Z), Image.NEAREST)
            zd = ImageDraw.Draw(z)
            hx, hy = hot
            zd.rectangle([hx * Z, hy * Z, hx * Z + Z - 1, hy * Z + Z - 1], outline=(230, 0, 0), width=2)
            x = 10 + k * (N * Z + 12)
            canvas.paste(z, (x, y0))
            d.text((x, y0 + N * Z + 3), 'MV_CURSOR_' + nm, font=font, fill=(0, 0, 0))
            d.text((x, y0 + N * Z + 20), ru, font=font, fill=(60, 60, 60))
        y0 += N * Z + 52
    notes = ['Красная клетка — горячая точка (куда указывает курсор). ×5 — на шахматке, чтобы видна была альфа (16 уровней).',
             'Контур — 1 пиксель вокруг всей формы. Тень курсора — мягкая, на 1 вправо и 2 вниз, как у окон. Ожидание — неподвижные песочные часы (без анимации).',
             'Стиль A выбран (2026-12-05). Обводка у часов и пальца — тонкая, как у остальных.', 'О4.7: SIZE_D1 (↖↘) и SIZE_D2 (↗↙) — для угла рамки, на утверждение.']
    for i, t in enumerate(notes):
        d.text((10, y0 + i * 20), t, font=font, fill=(40, 40, 40))
    canvas = canvas.crop((0, 0, cw, y0 + len(notes) * 20 + 10))
    canvas.save(os.path.join(here, 'o4-cursors.png'))


if __name__ == '__main__':
    main()
