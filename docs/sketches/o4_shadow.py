#!/usr/bin/env python3
"""О4.4 sketch for approval: window shadows as the screen will show them.

The hardware shadow (src/emu/gpu.c shadow_at: offset 4, 6; a 10-pixel falloff table; 40 % at most)
darkens the 24-bit output under a window on a hardware layer. Windows without a layer are baked into the
desktop (layer 7, RGB565) by the CPU with the same formula, each shadow over what is already there
(bottom to top), rounded to RGB565. The active window is on layer 0 with the hardware shadow.
Windows are plain: the frame and title have their own sketch.

    python3 docs/sketches/o4_shadow.py  ->  docs/sketches/o4-shadow.png
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 800, 600
SH_DX, SH_DY, SH_IN = 4, 6, 4
TAB = [256, 230, 198, 164, 130, 98, 70, 45, 25, 10]


def a256(a):
    return a + (a >> 7)


def strength(win, x, y):
    """shadow_at of the emulator (= the RTL) for an opaque window"""
    wx, wy, ww, wh = win['r']
    x0, x1 = wx + SH_DX + SH_IN, wx + SH_DX + ww - 1 - SH_IN
    y0, y1 = wy + SH_DY + SH_IN, wy + SH_DY + wh - 1 - SH_IN
    dx = x0 - x if x < x0 else x - x1 if x > x1 else 0
    dy = y0 - y if y < y0 else y - y1 if y > y1 else 0
    if dx >= 10 or dy >= 10:
        return 0
    k = (((TAB[dy] * 102) >> 8) * a256(255)) >> 8
    return (TAB[dx] * k) >> 8


def inside(win, x, y):
    wx, wy, ww, wh = win['r']
    return wx <= x < wx + ww and wy <= y < wy + wh


def covers(win, x, y):
    wx, wy, ww, wh = win['r']
    return not inside(win, x, y) and wx - 1 <= x <= wx + ww + 8 and wy + 1 <= y <= wy + wh + 10


def darken(c, s):
    return c - ((c * s) >> 8)


def q565(c):
    r, g, b = c
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return (r5 << 3 | r5 >> 2, g6 << 2 | g6 >> 4, b5 << 3 | b5 >> 2)


def content(win):
    """the window's own picture (RGB565): a light page with grey lines and a coloured block"""
    wx, wy, ww, wh = win['r']
    img = Image.new('RGB', (ww, wh), win['bg'])
    d = ImageDraw.Draw(img)
    for i, y in enumerate(range(18, wh - 20, 16)):
        d.rectangle([14, y, 14 + (ww - 40) * (5 + (i * 3) % 5) // 9, y + 5], fill=(176, 184, 194))
    d.rectangle([ww - 70, 16, ww - 16, 60], fill=win['accent'])
    return np.array(img)


def scene(desk, wins, active):
    """baked: desk + wins (bottom first) in RGB565; active on a layer with the hardware shadow"""
    buf = np.zeros((H, W, 3), dtype=np.int32)
    for y in range(H):
        for x in range(W):
            buf[y, x] = q565(desk(x, y))
    for win in wins:
        wx, wy, ww, wh = win['r']
        for y in range(max(0, wy + 1), min(H, wy + wh + 11)):
            for x in range(max(0, wx - 1), min(W, wx + ww + 9)):
                if covers(win, x, y):
                    s = strength(win, x, y)
                    buf[y, x] = q565(tuple(darken(int(c), s) for c in buf[y, x]))
        c = content(win)
        for y in range(wh):
            for x in range(ww):
                if 0 <= wy + y < H and 0 <= wx + x < W:
                    buf[wy + y, wx + x] = q565(tuple(int(v) for v in c[y, x]))
    out = buf.copy()
    ca = content(active)
    ax, ay, aw, ah = active['r']
    for y in range(H):
        for x in range(W):
            if inside(active, x, y):
                out[y, x] = q565(tuple(int(v) for v in ca[y - ay, x - ax]))
            elif covers(active, x, y):
                s = strength(active, x, y)
                out[y, x] = [darken(int(c), s) for c in buf[y, x]]
    return out.astype(np.uint8)


def dark_desk(x, y):
    return (0x20, 0x30, 0x40)


def light_desk(x, y):
    t = y / (H - 1)
    return (int(150 + 40 * t), int(170 + 30 * t), int(190 + 20 * t))


WINS = [
    {'r': (60, 50, 320, 210), 'bg': (240, 242, 245), 'accent': (70, 130, 200)},
    {'r': (230, 170, 330, 230), 'bg': (246, 246, 240), 'accent': (210, 120, 60)},
]
ACTIVE = {'r': (430, 300, 300, 200), 'bg': (250, 250, 252), 'accent': (60, 170, 110)}


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 15)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    a = Image.fromarray(scene(dark_desk, WINS, ACTIVE))
    b = Image.fromarray(scene(light_desk, WINS, ACTIVE))
    zooms = [((330, 30, 95, 71), 'угол тени впечатанного окна на столе'),
             ((395, 365, 95, 71), 'тень активного окна (слой) на впечатанном'),
             ((680, 460, 95, 71), 'угол тени активного окна (аппаратная)')]
    cw, ch = 1290, 1305
    canvas = Image.new('RGB', (cw, ch), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.4, эскиз: тени окон (рамки и заголовков нет — у них свой эскиз)', font=bold, fill=(0, 0, 0))
    canvas.paste(a, (10, 40))
    d.text((10, 646), 'Тёмный стол (сейчас 0x203040). Два левых окна впечатаны в стол, правое нижнее — активное, на слое.', font=font, fill=(0, 0, 0))
    d.text((10, 670), 'Светлый стол с градиентом (полосы — RGB565 стола), те же окна:', font=font, fill=(0, 0, 0))
    canvas.paste(b, (10, 694))
    y = 40
    for (zx, zy, zw, zh), label in zooms:
        crop = a.crop((zx, zy, zx + zw, zy + zh)).resize((zw * 4, zh * 4), Image.NEAREST)
        canvas.paste(crop, (830, y))
        d.rectangle([10 + zx, 40 + zy, 10 + zx + zw, 40 + zy + zh], outline=(255, 60, 60))
        d.text((830, y + zh * 4 + 2), '×4: ' + label, font=font, fill=(0, 0, 0))
        y += zh * 4 + 28
    notes = [
        'Тень — как в железе: сдвиг 4 вправо, 6 вниз,',
        'спад за 10 пикселей, не темнее 40 %.',
        'Впечатанная тень — та же формула, процессором,',
        'с округлением до RGB565 (утверждено 2026-12-04).',
        'Тени накладываются: тень верхнего окна',
        'затемняет и тень нижнего (средний увеличенный).',
        'Изменить вид тени = правка RTL и сборка ПЛИС.',
    ]
    for i, t in enumerate(notes):
        d.text((830, y + 4 + i * 20), t, font=font, fill=(40, 40, 40))
    canvas.save(os.path.join(here, 'o4-shadow.png'))


if __name__ == '__main__':
    main()
