#!/usr/bin/env python3
"""О4.7 sketch for approval: the desktop (layer 7): the background, a panel or none, where minimised
windows go, the volumes, the clock and the keyboard layout. Three arrangements, 800x600 at 1:1.

As the machine draws: RGB565; the background by the blitter's GRADV (4x4 ordered dither, src/emu/gpu.c);
text Liberation Sans as the approved fonts (A4, GLYPH mix); windows in the approved frame style B with the
approved shadow; icons drawn 8 times larger and scaled down to 32x32 (ARGB4444-like edges).

    python3 docs/sketches/o4_desk.py  ->  docs/sketches/o4-desk.png
    python3 docs/sketches/o4_desk.py --c sdk/os/wm/desk.h  ->  the desktop B's colours and icons for wm (committed)
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR   # noqa: E402
import o4_cursor as CU  # noqa: E402

W, H = 800, 600
STB = FR.STYLES[1]                     # the approved frame style
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
TOP, BOT = (0x2C, 0x40, 0x58), (0x14, 0x1C, 0x26)


def gradv(buf, x, y, w, h, c1, c2):
    """the blitter's GRADV"""
    for j in range(h):
        v = [((c1[k] * 65536 + ((c2[k] - c1[k]) * 65536 // max(1, h - 1)) * j) >> 16) for k in range(3)]
        for i in range(w):
            d = BAYER[j & 3][i & 3]
            r = min(255, v[0] + ((d << 3) >> 4)) >> 3
            g = min(255, v[1] + ((d << 2) >> 4)) >> 2
            b = min(255, v[2] + ((d << 3) >> 4)) >> 3
            buf[y + j, x + i] = (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def icon(kind):
    S, N = 8, 32
    im = Image.new('RGBA', (N * S, N * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    ol = (20, 24, 30, 255)
    w = int(1.2 * S)
    if kind == 'disk':                  # the image on SD1: a drive
        d.rounded_rectangle(P(3, 9, 29, 25), radius=3 * S, fill=(196, 202, 212, 255), outline=ol, width=w)
        d.rectangle(P(6, 19, 20, 21), fill=(90, 96, 106, 255))
        d.ellipse(P(23, 18, 26, 21), fill=(80, 200, 100, 255))
    elif kind == 'sd':                  # a card
        d.polygon(P(9, 3, 21, 3, 25, 7, 25, 29, 7, 29, 7, 5), fill=(60, 110, 190, 255), outline=ol)
        d.line(P(9, 3, 21, 3, 25, 7, 25, 29, 7, 29, 7, 5, 9, 3), fill=ol, width=w)
        for k in range(4):
            d.rectangle(P(10 + 3.5 * k, 5, 12 + 3.5 * k, 10), fill=(230, 200, 80, 255))
        d.rectangle(P(10, 16, 22, 25), fill=(240, 242, 246, 255))
    elif kind == 'ram':                 # a chip
        d.rectangle(P(7, 8, 25, 24), fill=(50, 54, 62, 255), outline=ol, width=w)
        for k in range(5):
            d.rectangle(P(9 + 3.5 * k, 4, 11 + 3.5 * k, 8), fill=(200, 200, 205, 255))
            d.rectangle(P(9 + 3.5 * k, 24, 11 + 3.5 * k, 28), fill=(200, 200, 205, 255))
        d.text((10 * S, 11 * S), 'R', fill=(230, 230, 230, 255), font=ImageFont.truetype(FR.BOLD, 9 * S))
    elif kind == 'trash':
        d.rectangle(P(8, 9, 24, 11), fill=(200, 206, 214, 255), outline=ol, width=w)
        d.rectangle(P(13, 6, 19, 9), outline=ol, width=w)
        d.polygon(P(9, 11, 23, 11, 21.5, 29, 10.5, 29), fill=(200, 206, 214, 255), outline=ol)
        d.line(P(9, 11, 23, 11, 21.5, 29, 10.5, 29, 9, 11), fill=ol, width=w)
        for xx in (13, 16, 19):
            d.line(P(xx, 14, xx, 26), fill=(110, 116, 126, 255), width=w)
    elif kind == 'win':                 # a minimised window
        d.rectangle(P(3, 6, 29, 27), fill=(247, 247, 247, 255), outline=(44, 68, 108, 255), width=w)
        d.rectangle(P(3, 6, 29, 11), fill=(60, 90, 140, 255))
        for yy in (15, 19, 23):
            d.line(P(7, yy, 24, yy), fill=(150, 150, 150, 255), width=w)
    elif kind == 'logo':                # Malvina: a flower-like mark (placeholder)
        for a in range(5):
            import math
            t = math.radians(a * 72 - 90)
            cx, cy = 16 + 7 * math.cos(t), 16 + 7 * math.sin(t)
            d.ellipse(P(cx - 6, cy - 6, cx + 6, cy + 6), fill=(120, 170, 240, 255))
        d.ellipse(P(12, 12, 20, 20), fill=(250, 210, 90, 255))
    return im.resize((N, N), Image.LANCZOS)


def small(im, n):
    return im.resize((n, n), Image.LANCZOS)


def label(buf, x, y, s, w=80):
    """an icon's name: white on a soft dark box, centred under the icon at x (its middle)"""
    tw = FR.width(FR.REG, 12, s)
    bx = x - tw // 2 - 3
    for yy in range(y - 11, y + 4):
        for xx in range(bx, bx + tw + 6):
            buf[yy, xx] = (buf[yy, xx] * 140) >> 8
    FR.text(buf, FR.REG, 12, x - tw // 2, y, s, (240, 242, 246))


def desk_icon(buf, kind, x, y, name):
    FR.put(buf, icon(kind), x - 16, y)
    label(buf, x, y + 46, name)


def windows(buf, y0=0):
    back, front = (60, 70 + y0, 380, 240), (300, 170 + y0, 400, 250)
    FR.shadow(buf, back)
    FR.window(buf, STB, *back, 'Документы', False)
    FR.shadow(buf, front)
    FR.window(buf, STB, *front, 'Терминал', True)


def screen_a():
    """a panel at the bottom: the menu button, a button per window, the layout and the clock"""
    b = np.zeros((H, W, 3), np.int32)
    gradv(b, 0, 0, W, H - 32, TOP, BOT)
    windows(b)
    PH = 32
    FR.rect(b, 0, H - PH, W, PH, (0x10, 0x16, 0x1E))
    FR.rect(b, 0, H - PH, W, 1, (0x3A, 0x48, 0x5A))
    FR.put(b, small(icon('logo'), 24), 8, H - PH + 4)
    FR.text(b, FR.BOLD, 13, 36, H - 11, 'Malvina', (236, 238, 242))
    x = 110
    for title, state in (('Документы', 'off'), ('Терминал', 'on'), ('Калькулятор', 'min')):
        col = (60, 90, 140) if state == 'on' else (0x24, 0x2E, 0x3A)
        FR.rect(b, x, H - PH + 4, 150, PH - 8, col)
        FR.put(b, small(icon('win'), 16), x + 6, H - PH + 8)
        FR.text(b, FR.REG if state != 'on' else FR.BOLD, 12, x + 28, H - 12, title, (160, 166, 176) if state == 'min' else (236, 238, 242))
        x += 156
    FR.text(b, FR.BOLD, 12, W - 88, H - 12, 'RU', (200, 206, 214))
    FR.text(b, FR.REG, 13, W - 56, H - 11, '12:45', (236, 238, 242))
    return b


def screen_b():
    """a bar at the top (the focused program's name and menus); minimised windows as icons at the bottom"""
    b = np.zeros((H, W, 3), np.int32)
    BH = 24
    gradv(b, 0, BH, W, H - BH, TOP, BOT)
    windows(b, 10)
    FR.rect(b, 0, 0, W, BH, (236, 238, 242))
    FR.rect(b, 0, BH - 1, W, 1, (176, 182, 192))
    FR.put(b, small(icon('logo'), 20), 6, 2)
    x = 32 + FR.text(b, FR.BOLD, 13, 32, 17, 'Терминал', (24, 28, 34)) + 18
    for m in ('Файл', 'Правка', 'Вид', 'Окно', 'Справка'):
        x += FR.text(b, FR.REG, 13, x, 17, m, (24, 28, 34)) + 16
    FR.text(b, FR.BOLD, 12, W - 88, 17, 'RU', (60, 66, 74))
    FR.text(b, FR.REG, 13, W - 56, 17, '12:45', (24, 28, 34))
    desk_icon(b, 'win', 40, H - 66, 'Калькулятор')
    desk_icon(b, 'disk', W - 44, 40, 'Диск')
    desk_icon(b, 'sd', W - 44, 110, 'SD2')
    desk_icon(b, 'trash', W - 44, H - 66, 'Корзина')
    return b


def screen_c():
    """no panel: the volumes and the trash as icons, minimised windows as icons at the bottom, the clock in
    the corner of the desktop"""
    b = np.zeros((H, W, 3), np.int32)
    gradv(b, 0, 0, W, H, TOP, BOT)
    windows(b, 0)
    for k, (kind, name) in enumerate((('disk', 'Диск'), ('sd', 'SD2'), ('ram', 'RAM'))):
        desk_icon(b, kind, W - 44, 16 + 70 * k, name)
    desk_icon(b, 'trash', W - 44, H - 66, 'Корзина')
    desk_icon(b, 'win', 40, H - 66, 'Калькулятор')
    FR.text(b, FR.BOLD, 12, 12, 22, 'RU', (200, 206, 214))
    FR.text(b, FR.REG, 13, 36, 22, '12:45', (236, 238, 242))
    return b


def main():
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    shots = [('A', 'панель внизу: кнопка «Malvina» (меню программ), по кнопке на окно, раскладка и часы', screen_a()),
             ('B', 'строка сверху: программа в фокусе и её меню, раскладка, часы; свёрнутые окна и тома — значками', screen_b()),
             ('C', 'без панели: тома, корзина и свёрнутые окна — значками на столе, часы в углу', screen_c())]
    arrow = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))
    for _, _, s in shots:
        CU.show(s, arrow, 520, 400)
    CW = 1640
    canvas = Image.new('RGB', (CW, 40 + 2 * (H + 60) + 130), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: рабочий стол (800×600, 1:1), три раскладки; рамки — утверждённый стиль B', font=bold, fill=(0, 0, 0))
    for k, (n, ru, s) in enumerate(shots):
        x, y = 10 + (k % 2) * (W + 20), 40 + (k // 2) * (H + 60)
        d.text((x, y), '%s: %s' % (n, ru), font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(s.astype(np.uint8)), (x, y + 22))
    x, y = 10 + W + 20, 40 + H + 60 + 22
    notes = ['Фон — градиент блиттера (GRADV, с упорядоченным', 'смешением 4×4), от #2C4058 к #141C26.',
             'Картинка на фоне — позже, из файла.', '',
             'Значки 32×32: Диск (образ SD1), SD2, RAM, Корзина,', 'свёрнутое окно; знак «Malvina» — заготовка.',
             'Подписи — Liberation Sans 12 на тёмной подложке.', '',
             'Что решить: раскладку (A / B / C); где меню программ', '(B — общая строка меню, как у Mac / Amiga: это', 'решение и для toolkit — меню окна или строка сверху).']
    for i, t in enumerate(notes):
        d.text((x, y + i * 22), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o4-desk.png'))


def emit_c(path):
    """the approved desktop B (and the Dock A of o4_dock.py): colours, the icons as ARGB4444 (each channel >> 4)"""
    out = ['/* generated by docs/sketches/o4_desk.py --c (the approved sketches o4-desk.png B, o4-dock.png A): do not edit.',
           ' * Icons ARGB4444, a pixel a 16-bit word: A R G B nibbles, rows of the icon\'s width. */']
    cols = dict(TOP=TOP, BOT=BOT, BAR=(236, 238, 242), BAR_LINE=(176, 182, 192), BAR_TEXT=(24, 28, 34), BAR_LAYOUT=(60, 66, 74),
                LABEL=(240, 242, 246), DOCK=(10, 14, 20), DOCK_LINE=(90, 104, 124), DOCK_DOT=(200, 220, 255),
                SW_BG=(40, 46, 56), SW_LINE=(20, 24, 30), SW_SEL=(60, 90, 140), SW_TEXT=(236, 238, 242), SW_DIM=(176, 184, 196), SW_OFF=(80, 88, 102))   # SW_: Alt+Tab (o4-dock.png C)
    for k, v in cols.items():
        out.append('#define DESK_%s 0xFF%02X%02X%02Xu' % ((k,) + tuple(v)))
    out.append('#define DESK_DOCK_A 145                 /* the Dock\'s base over the desktop: mix alpha (A(145) = 146 of 256) */')
    out.append('#define DESK_LABEL_A 116                /* an icon name\'s box: black, A(116) = 116 */')
    out.append('#define DESK_BAR_NAME_X 40              /* the program\'s name in the bar: 8 after the sign\'s 32 (О6.4, o6-long.png) */')
    for name, kind, n in (('logo', 'logo', 20), ('disk', 'disk', 32), ('win', 'win', 24), ('trash', 'trash', 24), ('win48', 'win', 48), ('sd', 'sd', 32),
                         ('win16', 'win', 16), ('trash16', 'trash', 16)):   # О6.4: the Dock's small icons (o6-long.png B)
        a = np.asarray(small(icon(kind), n)).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out.append('#define DESK_%s_N %d' % (name.upper(), n))
        out.append('static const uint16_t desk_%s[%d * %d] = {' % (name, n, n))
        for j in range(n):
            out.append('\t' + ', '.join('0x%04X' % int(x) for x in v[j]) + ',')
        out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
    else:
        main()
