#!/usr/bin/env python3
"""О4.7 sketch for approval: where the running programs are shown (the desktop B has a top bar with the
focused program's menus). Three ways, 800x600 at 1:1, the approved frames, desktop, fonts and cursor:
  A: a dock at the bottom, always there, in the desktop (windows kept above it);
  B: the same dock hidden, shown when the pointer touches the bottom edge, on the layer reserved for menus;
  C: no dock: a menu "Окна" in the top bar and an Alt+Tab switcher; minimised windows as desktop icons.

    python3 docs/sketches/o4_dock.py  ->  docs/sketches/o4-dock.png
"""
import math
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR    # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_cursor as CU   # noqa: E402

W, H = 800, 600


def app(kind, n=32):
    """a program's icon, 8x supersampled"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 32 for c in v]
    ol = (20, 24, 30, 255)
    w = int(1.2 * S)
    if kind == 'term':
        d.rounded_rectangle(P(3, 5, 29, 27), radius=3 * S, fill=(30, 34, 40, 255), outline=ol, width=w)
        d.line(P(8, 12, 12, 15, 8, 18), fill=(120, 230, 120, 255), width=int(1.8 * S))
        d.line(P(14, 19, 20, 19), fill=(220, 220, 220, 255), width=int(1.8 * S))
    elif kind == 'docs':
        d.polygon(P(7, 3, 21, 3, 26, 8, 26, 29, 7, 29), fill=(250, 250, 250, 255), outline=ol)
        d.line(P(7, 3, 21, 3, 26, 8, 26, 29, 7, 29, 7, 3), fill=ol, width=w)
        for yy in (12, 16, 20, 24):
            d.line(P(11, yy, 22, yy), fill=(120, 130, 150, 255), width=w)
    elif kind == 'calc':
        d.rounded_rectangle(P(6, 3, 26, 29), radius=3 * S, fill=(80, 86, 96, 255), outline=ol, width=w)
        d.rectangle(P(9, 6, 23, 11), fill=(190, 220, 190, 255))
        for r in range(3):
            for c in range(3):
                d.rectangle(P(9 + 5 * c, 14 + 5 * r, 12 + 5 * c, 17 + 5 * r), fill=(230, 160, 60, 255) if c == 2 else (230, 232, 236, 255))
    elif kind == 'paint':
        d.ellipse(P(3, 5, 29, 27), fill=(240, 220, 180, 255), outline=ol, width=w)
        for (x, y), col in zip(((10, 11), (16, 9), (22, 12), (21, 19)), ((220, 60, 50), (60, 140, 220), (70, 180, 90), (240, 200, 60))):
            d.ellipse(P(x - 2.5, y - 2.5, x + 2.5, y + 2.5), fill=col + (255,))
        d.ellipse(P(9, 18, 14, 23), fill=(255, 255, 255, 0), outline=ol, width=w)
    elif kind == 'clock':
        d.ellipse(P(3, 3, 29, 29), fill=(250, 250, 250, 255), outline=ol, width=int(1.6 * S))
        d.line(P(16, 16, 16, 8), fill=ol, width=int(1.6 * S))
        d.line(P(16, 16, 22, 19), fill=ol, width=int(1.6 * S))
    elif kind == 'files':
        d.polygon(P(3, 8, 12, 8, 14, 11, 29, 11, 29, 27, 3, 27), fill=(240, 196, 80, 255))
        d.line(P(3, 8, 12, 8, 14, 11, 29, 11, 29, 27, 3, 27, 3, 8), fill=ol, width=w)
    return im.resize((n, n), Image.LANCZOS)


DOCK = [('files', 'Файлы', True), ('term', 'Терминал', True), ('docs', 'Документы', True), ('calc', 'Калькулятор', True),
        ('paint', 'Рисовалка', False), ('clock', 'Часы', False)]


def dock(b, y, alpha_bg=None):
    """the dock: 40-pixel icons, a dot under a running program, a line, then the minimised windows"""
    n = len(DOCK) + 2
    dw = n * 48 + 24
    x0 = (W - dw) // 2
    # the base: dark, translucent over the desktop (blended once: the desktop is drawn by the server)
    for yy in range(y, y + 56):
        for xx in range(x0, x0 + dw):
            if (yy in (y, y + 55)) and (xx in (x0, x0 + dw - 1)):
                continue
            b[yy, xx] = (b[yy, xx] * 110 + np.array(FR.q((10, 14, 20))) * 146) >> 8
    FR.rect(b, x0 + 1, y, dw - 2, 1, (90, 104, 124))
    x = x0 + 12
    for kind, name, run in DOCK:
        FR.put(b, app(kind, 40), x + 4, y + 6)
        if run:
            FR.rect(b, x + 22, y + 50, 4, 3, (200, 220, 255))
        x += 48
    FR.rect(b, x + 1, y + 10, 1, 36, (90, 104, 124))
    x += 6
    FR.put(b, DK.small(DK.icon('win'), 40), x + 4, y + 6)       # a minimised window
    x += 48
    FR.put(b, DK.small(DK.icon('trash'), 40), x + 4, y + 6)
    return x0, dw


def tip(b, x, y, s):
    tw = FR.width(FR.REG, 12, s)
    FR.rect(b, x - tw // 2 - 6, y, tw + 12, 20, (250, 250, 220))
    TK.frame(b, x - tw // 2 - 6, y, tw + 12, 20, (120, 128, 140))
    FR.text(b, FR.REG, 12, x - tw // 2, y + 14, s, (30, 34, 40))


def base(windows_y=48, bottom=600):
    b = np.zeros((H, W, 3), np.int32)
    DK.gradv(b, 0, 24, W, H - 24, DK.TOP, DK.BOT)
    back, front = (60, windows_y, 380, 240), (300, windows_y + 90, 400, min(250, bottom - windows_y - 100))
    FR.shadow(b, back)
    FR.window(b, DK.STB, *back, 'Документы', False)
    FR.shadow(b, front)
    FR.window(b, DK.STB, *front, 'Терминал', True)
    TK.topbar(b, None, 'Терминал')
    return b


def screen_a():
    b = base(48, 600 - 64)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    x0, dw = dock(b, H - 60)
    tip(b, x0 + 12 + 48 * 3 + 24, H - 86, 'Калькулятор')
    arrow = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))
    CU.show(b, arrow, x0 + 12 + 48 * 3 + 22, H - 40)
    return b


def screen_b():
    b = base(48, 600)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    x0, dw = dock(b, H - 60)                       # shown: the pointer at the bottom edge
    arrow = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))
    CU.show(b, arrow, x0 + dw - 90, H - 4)
    return b


def screen_c():
    b = base(48, 600)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    DK.desk_icon(b, 'win', 40, H - 66, 'Калькулятор')
    DK.desk_icon(b, 'trash', W - 44, H - 66, 'Корзина')
    # the "Окна" menu open in the top bar: a menu item at the right of the program's menus
    x = 32 + FR.width(FR.BOLD, 13, 'Терминал') + 10
    for m in ('Файл', 'Правка', 'Вид', 'Справка'):
        x += FR.width(FR.REG, 13, m) + 16
    mw = FR.width(FR.REG, 13, 'Окна') + 16
    FR.rect(b, x, 0, mw, 23, TK.ACC)
    FR.text(b, FR.REG, 13, x + 8, 17, 'Окна', (255, 255, 255))
    TK.menu(b, x, 23, [('Файлы', '', 'normal'), ('Терминал', '', 'checked'), ('Документы', '', 'hover'), ('Калькулятор (свёрнуто)', '', 'normal'), None,
                       ('Запустить…', 'Alt+R', 'normal')], True)
    # the Alt+Tab switcher in the middle (drawn over everything: the reserved layer)
    sw, sh = 420, 110
    sx, sy = (W - sw) // 2, 380
    FR.shadow(b, (sx, sy, sw, sh))
    FR.rect(b, sx, sy, sw, sh, (40, 46, 56))
    TK.frame(b, sx, sy, sw, sh, (20, 24, 30))
    for k, (kind, name, _) in enumerate(DOCK[:4]):
        x = sx + 24 + k * 100
        if k == 2:
            FR.rect(b, x - 10, sy + 12, 68, 64, (60, 90, 140))
        FR.put(b, app(kind, 48), x, sy + 18)
    FR.text(b, FR.BOLD, 13, sx + (sw - FR.width(FR.BOLD, 13, 'Документы')) // 2, sy + 96, 'Документы', (236, 238, 242))
    return b


def main():
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    shots = [('A', 'Dock внизу всегда (в столе, окна выше него; поле окон 800×512)', screen_a()),
             ('B', 'Dock выезжает, когда мышь у нижнего края (на слое меню; окна до низа)', screen_b()),
             ('C', 'без Dock: меню «Окна» сверху и Alt+Tab; свёрнутые — значками', screen_c())]
    CW = 1640
    canvas = Image.new('RGB', (CW, 40 + 2 * (H + 60) + 40), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: где видны запущенные программы (стол B со строкой сверху)', font=bold, fill=(0, 0, 0))
    for k, (n, ru, s) in enumerate(shots):
        x, y = 10 + (k % 2) * (W + 20), 40 + (k // 2) * (H + 60)
        d.text((x, y), '%s: %s' % (n, ru), font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(s.astype(np.uint8)), (x, y + 22))
    x, y = 10 + W + 20, 40 + H + 60 + 22
    notes = ['Dock: значки программ 40×40 (закреплённые и запущенные),', 'точка под запущенной; за чертой — свёрнутые окна и корзина.',
             'Щелчок: запущенная — её окна наверх; нет — запуск.', 'Подсказка с именем — при наведении.', '',
             'A: всегда виден, рисуется в столе, слоя не берёт;', '   окна не заходят ниже него.',
             'B: спрятан, выезжает на зарезервированном слое меню', '   (меню и Dock не бывают открыты вместе);',
             '   окна — во весь экран под строкой.',
             'C: без Dock; список — в меню «Окна», переключение —', '   Alt+Tab (окно посередине, тоже на слое меню).', '',
             'Alt+Tab можно добавить и к A / B.', 'Значки программ — заготовки.']
    for i, t in enumerate(notes):
        d.text((x, y + i * 22), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o4-dock.png'))


if __name__ == '__main__':
    main()
