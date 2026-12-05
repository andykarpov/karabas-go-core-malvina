#!/usr/bin/env python3
"""О4.7 sketch for approval (the user, 2026-12-05: "у скроллбаров не хватает кнопок с треугольничками"): scroll
bars with arrow buttons at their ends, in the list and alone, vertical and horizontal. Finish B. Two looks:
A - the buttons as small raised boxes (a button's gradient and frame), B - flat: only the triangle on the track,
a box shown under the pointer and pressed. The bar 16 wide (was 14) so the button is square.

    python3 docs/sketches/o4_scroll.py  ->  docs/sketches/o4-scroll.png
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_toolkit as TK  # noqa: E402
import o4_desk as DK     # noqa: E402

SB = 16
TRACK, EDGE = (236, 238, 242), (210, 214, 220)
TH_T, TH_B = (200, 206, 216), (176, 184, 196)
ARROW = (90, 98, 110)


def tri(kind, col, n=16):
    """a small triangle (A4 as the marks), pointing up / down / left / right"""
    S = 8
    im = Image.new('L', (n * S, n * S), 0)
    d = ImageDraw.Draw(im)
    c = n / 2
    pts = {'up': [(c - 4, c + 2), (c + 4, c + 2), (c, c - 2.5)], 'down': [(c - 4, c - 2), (c + 4, c - 2), (c, c + 2.5)],
           'left': [(c + 2, c - 4), (c + 2, c + 4), (c - 2.5, c)], 'right': [(c - 2, c - 4), (c - 2, c + 4), (c + 2.5, c)]}[kind]
    d.polygon([(x * S, y * S) for x, y in pts], fill=255)
    a = np.asarray(im.resize((n, n), Image.LANCZOS)).astype(np.int32)
    out = np.zeros((n, n, 4), np.uint8)
    out[..., :3] = col
    out[..., 3] = (a * 15 + 127) // 255 * 17
    return Image.fromarray(out, 'RGBA')


def arrow_btn(b, x, y, kind, look, state='normal'):
    if look == 'A' or state != 'normal':
        top, bot, line = {'normal': ((255, 255, 255), (228, 231, 236), TK.LINE), 'hover': ((252, 253, 255), (226, 233, 244), TK.ACC_L),
                          'pressed': ((196, 204, 216), (212, 218, 228), (110, 120, 136))}[state]
        TK.box(b, x, y, SB, SB, top, bot, True)
        TK.frame(b, x, y, SB, SB, line)
    TK.FR.put(b, tri(kind, ARROW), x, y)


def vbar(b, x, y, h, pos, size, look, states=('normal', 'normal')):
    TK.rect(b, x, y, SB, h, TRACK)
    TK.rect(b, x, y, 1, h, EDGE)
    arrow_btn(b, x, y, 'up', look, states[0])
    arrow_btn(b, x, y + h - SB, 'down', look, states[1])
    DK.gradv(b, x + 4, y + SB + 2 + pos, 9, size, TH_T, TH_B)


def hbar(b, x, y, w, pos, size, look, states=('normal', 'normal')):
    TK.rect(b, x, y, w, SB, TRACK)
    TK.rect(b, x, y, w, 1, EDGE)
    arrow_btn(b, x, y, 'left', look, states[0])
    arrow_btn(b, x + w - SB, y, 'right', look, states[1])
    DK.gradv(b, x + SB + 2 + pos, y + 4, size, 9, TH_T, TH_B)


def listbox(b, x, y, w, h, items, sel, look):
    TK.rect(b, x, y, w, h, TK.FIELD)
    TK.frame(b, x, y, w, h, TK.LINE, cut=False)
    for k, it in enumerate(items):
        yy = y + 1 + 20 * k
        if yy + 20 > y + h - 1:
            break
        if k == sel:
            TK.rect(b, x + 1, yy, w - 2 - SB - 1, 20, TK.ACC)
        TK.label(b, x + 8, yy + 15, it, (255, 255, 255) if k == sel else TK.TXT)
    vbar(b, x + w - 1 - SB, y + 1, h - 2, 14, 46, look)


def panel(look):
    W, H = 600, 230
    b = np.zeros((H, W, 3), np.int32)
    b[:, :] = TK.PAGE
    listbox(b, 16, 16, 182, 142, ['Диск', 'Терминал', 'Документы', 'Калькулятор', 'Рисовалка', 'Часы', 'Ещё одна'], 1, look)
    vbar(b, 230, 16, 160, 20, 40, look)
    vbar(b, 270, 16, 160, 20, 40, look, ('hover', 'normal'))
    vbar(b, 310, 16, 160, 20, 40, look, ('normal', 'pressed'))
    hbar(b, 360, 16, 220, 40, 60, look)
    hbar(b, 360, 56, 220, 40, 60, look, ('hover', 'normal'))
    hbar(b, 360, 96, 220, 40, 60, look, ('normal', 'pressed'))
    TK.label(b, 230, 200, 'обычная · стрелка под мышью · стрелка нажата', TK.TXT_OFF)
    return b


def main():
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    shots = [('A', 'кнопки-стрелки — объёмные квадратики, как маленькие кнопки', panel('A')),
             ('B', 'плоские: только треугольник; квадратик появляется под мышью и при нажатии', panel('B'))]
    canvas = Image.new('RGB', (2 * 600 * 2 // 2 * 2 // 2 + 40, 40 + 2 * (230 * 2 + 40)), (255, 255, 255))
    canvas = Image.new('RGB', (1220, 40 + 2 * (460 + 40)), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: полосы прокрутки с кнопками-стрелками (ширина 16), ×2', font=bold, fill=(0, 0, 0))
    for k, (n, ru, s) in enumerate(shots):
        y = 40 + k * 500
        d.text((10, y), '%s: %s' % (n, ru), font=ui, fill=(0, 0, 0))
        big = Image.fromarray(s.astype(np.uint8)).resize((1200, 460), Image.NEAREST)
        canvas.paste(big, (10, y + 24))
    canvas.save(os.path.join(HERE, 'o4-scroll.png'))


if __name__ == '__main__':
    main()
