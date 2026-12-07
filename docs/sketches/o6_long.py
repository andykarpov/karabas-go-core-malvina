#!/usr/bin/env python3
"""О6.4 sketches for approval: many programs at once and the programs' own icons. One sheet, 800x600 screens 1:1 in
the approved look (o6_desk.py's desktop, Dock, top bar):
    o6-long.png   Alt+Tab with more programs than its 7 cells (A now, B arrows, C smaller cells); the Dock longer
                  than the screen (A now, B smaller icons, C arrows); Terminal's and Programs' icons; the sign's fill
    python3 docs/sketches/o6_long.py  ->  docs/sketches/o6-long.png
    python3 docs/sketches/o6_long.py --icons  ->  sdk/apps/term/icon.png, sdk/apps/apps/icon.png (committed)
What the emulator showed (tests/o6long, 2026-12-07): 16 copies of Clock run (the 17th: no memory), the Dock holds
them; the sign's Programs submenu with 40 programs scrolls (OS-API 61, done); Alt+Tab shows 7 of 16, no sign of more.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402

W, H = OD.W, OD.H
SW_BG, SW_LINE, SW_SEL, SW_TEXT, SW_DIM = (0x28, 0x2E, 0x38), (0x14, 0x18, 0x1E), (0x3C, 0x5A, 0x8C), (0xEC, 0xEE, 0xF2), (0xB0, 0xB8, 0xC4)
KINDS = ['files', 'term', 'settings', 'clock', 'paint', 'lua', 'calc', 'docs']
NAMES = {'files': 'Файлы', 'term': 'Терминал', 'settings': 'Настройки', 'clock': 'Часы', 'paint': 'Рисовалка',
         'lua': 'Lua', 'calc': 'Калькулятор', 'docs': 'Блокнот', 'apps': 'Программы'}


# ------------------------------------------------------------------ the new icons
def apps_icon(n):
    """Programs (Все программы…): 3 x 3 rounded tiles, as a grid of programs"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 32 for c in v]
    ol = (20, 24, 30, 255)
    cols = [(240, 196, 80), (90, 150, 230), (110, 190, 110), (230, 110, 90), (150, 120, 210), (90, 190, 200),
            (240, 160, 70), (200, 90, 150), (130, 140, 160)]
    for r in range(3):
        for c in range(3):
            x, y = 4 + 9 * c, 4 + 9 * r
            d.rounded_rectangle(P(x, y, x + 7, y + 7), radius=1.6 * S * n / 32, fill=cols[3 * r + c] + (255,), outline=ol, width=max(1, int(0.9 * S * n / 32)))
    return im.resize((n, n), Image.LANCZOS)


def icon(kind, n):
    if kind == 'apps':
        return DS.to4444(apps_icon(n))
    return OD.prog_icon(kind, n)


# ------------------------------------------------------------------ Alt+Tab
def switcher(b, kinds, sel, first, cell=100, ic=48, arrows=False, count=None):
    m = len(kinds)
    w, h = cell * m + 20 + (36 if arrows else 0), 110 if ic == 48 else 92
    x0, y0 = (W - w) // 2, (H - h) // 2
    FR.shadow(b, (x0, y0, w, h))
    TK.rect(b, x0, y0, w, h, SW_BG)
    TK.rect(b, x0 + 1, y0, w - 2, 1, SW_LINE); TK.rect(b, x0 + 1, y0 + h - 1, w - 2, 1, SW_LINE)
    TK.rect(b, x0, y0 + 1, 1, h - 2, SW_LINE); TK.rect(b, x0 + w - 1, y0 + 1, 1, h - 2, SW_LINE)
    xs = x0 + 10 + (18 if arrows else 0)
    for k, kind in enumerate(kinds):
        x = xs + k * cell
        on = first + k == sel
        if on:
            TK.rect(b, x + 4, y0 + 8, cell - 8, h - 16, SW_SEL)
        DS.put(b, icon(kind, ic), x + (cell - ic) // 2, y0 + (16 if ic == 48 else 14))
        name = OD.clip(NAMES[kind], OD.B if on else OD.R, 13 if ic == 48 else 12, cell - 8)
        px = 13 if ic == 48 else 12
        tw = FR.width(OD.B if on else OD.R, px, name)
        FR.text(b, OD.B if on else OD.R, px, x + (cell - tw) // 2, y0 + (86 if ic == 48 else 70), name, SW_TEXT if on else SW_DIM)
    if arrows:                                   # the triangles: more on that side (dim: nothing more)
        for side, more in ((0, first > 0), (1, first + m < count)):
            cx, cy = (x0 + 14 if side == 0 else x0 + w - 14), y0 + h // 2
            c = SW_TEXT if more else (0x50, 0x58, 0x66)
            for j in range(6):
                xx = cx - 3 + j if side == 0 else cx + 3 - j
                TK.rect(b, xx, cy - j, 1, 2 * j + 1, c)
    if count is not None:
        s = '%d из %d' % (sel + 1, count)
        tw = FR.width(OD.R, 12, s)
        FR.text(b, OD.R, 12, x0 + w - tw - 10, y0 + h - 4, s, SW_DIM)


def progs16():
    return [KINDS[k % len(KINDS)] for k in range(16)]


def alt_a():
    b = OD.desk('Часы', ())
    OD.topbar(b, 'Часы', ('Файл', 'Справка'))
    OD.dock(b, [], progs16()[:12])
    ks = progs16()
    switcher(b, ks[3:10], 9, 3)
    return b


def alt_b():
    b = OD.desk('Часы', ())
    OD.topbar(b, 'Часы', ('Файл', 'Справка'))
    OD.dock(b, [], progs16()[:12])
    ks = progs16()
    switcher(b, ks[3:10], 9, 3, arrows=True, count=16)
    return b


def alt_c():
    b = OD.desk('Часы', ())
    OD.topbar(b, 'Часы', ('Файл', 'Справка'))
    OD.dock(b, [], progs16()[:12])
    ks = progs16()
    switcher(b, ks[0:10], 9, 0, cell=68, ic=32, arrows=True, count=16)
    return b


# ------------------------------------------------------------------ the Dock longer than the screen
def dock_row(b, kinds, run, pitch=32, n=24, arrows=None):
    """a Dock of the given kinds (run: a dot), the line, the trash; arrows=(left_more, right_more): triangles at
    its ends (each 16 wide); the screen cuts what does not fit (as wm now)"""
    dh, top = 32, 3 + (24 - n) // 2
    M, G = 8, 8
    aw = 16 if arrows else 0
    w = min(W, M + aw + pitch * (len(kinds) + 1) + G + aw + M)
    x0, y = (W - w) // 2, H - dh - 4
    DS.mix(b, x0 + 1, y + 1, w - 2, dh - 2, DS.DOCK)
    b[y, x0 + 1:x0 + w - 1] = DS.LINE
    x, off = x0 + M + aw, (pitch - n) // 2
    room = x0 + w - M - aw - pitch - G       # the trash and the line stay
    for k, kind in enumerate(kinds):
        if x + pitch > room:
            break
        DS.put(b, icon(kind, n), x + off, y + top)
        if run[k]:
            b[y + dh - 5:y + dh - 3, x + pitch // 2 - 2:x + pitch // 2 + 2] = DS.DOT
        x += pitch
    if arrows:
        for side, more in ((0, arrows[0]), (1, arrows[1])):
            cx = x0 + M + 6 if side == 0 else x0 + w - M - 6
            c = (236, 238, 242) if more else (90, 96, 106)
            for j in range(5):
                xx = cx - 2 + j if side == 0 else cx + 2 - j
                b[y + 16 - j:y + 17 + j, xx] = c
    x = room
    b[y + 6:y + dh - 6, x + 4] = DS.LINE
    DS.put(b, DS.to4444(DK.small(DK.icon('trash'), n)), x + G + off, y + top)


def many():
    ks = [KINDS[k % len(KINDS)] for k in range(28)]
    run = [k % 3 != 1 for k in range(28)]
    return ks, run


def dock_a():
    b = OD.desk()
    OD.topbar(b, 'Файлы', ('Файл', 'Правка', 'Вид', 'Справка'))
    ks, run = many()
    dock_row(b, ks, run)
    return b


def dock_b():
    b = OD.desk()
    OD.topbar(b, 'Файлы', ('Файл', 'Правка', 'Вид', 'Справка'))
    ks, run = many()
    dock_row(b, ks, run, pitch=24, n=16)
    return b


def dock_c():
    b = OD.desk()
    OD.topbar(b, 'Файлы', ('Файл', 'Правка', 'Вид', 'Справка'))
    ks, run = many()
    dock_row(b, ks[4:], run[4:], arrows=(True, True))
    return b


# ------------------------------------------------------------------ the icons, the sign
def icons_screen():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], ['term', 'apps'] if False else ['term'])
    cx, cy, cw, ch = OD.win(b, 173, 128, 454, 304, 'Программы', True, ('close',))
    for k, kind in enumerate(['files', 'settings', 'term', 'apps']):
        x = cx + 18 + k * 106
        if k == 2:
            TK.rect(b, x, cy + 16, 102, 88, OD.ACC_L)
        DS.put(b, icon(kind, 48), x + 27, cy + 26)
        name = NAMES[kind]
        TK.label(b, x + (102 - FR.width(OD.R, 13, name)) // 2, cy + 92, name, OD.TXT)
    # the sizes: 48 / 24 / 16 of both, on a light strip
    TK.rect(b, 20, 460, 340, 84, (246, 247, 249))
    x = 32
    for kind in ('term', 'apps'):
        for n in (48, 24, 16):
            DS.put(b, icon(kind, n), x, 470 + (48 - n) // 2)
            x += n + 14
        x += 14
    FR.text(b, OD.R, 12, 32, 540, 'Терминал: 48 24 16          Программы: 48 24 16', OD.TXT)
    return b


def sign(pad):
    b = OD.desk('Файлы', ())
    BH = 24
    TK.rect(b, 0, 0, W, BH, (236, 238, 242))
    TK.rect(b, 0, BH - 1, W, 1, (176, 182, 192))
    TK.rect(b, 0, 0, 32, BH - 1, OD.ACC)
    FR.put(b, DK.small(DK.icon('logo'), 20), 6, 2)
    x = 32 + pad
    x += TK.label(b, x, 17, 'Файлы', (24, 28, 34), OD.B) + 10
    for m in ('Файл', 'Правка', 'Вид', 'Справка'):
        TK.label(b, x + 8, 17, m, (24, 28, 34))
        x += FR.width(OD.R, 13, m) + 16
    OD.menu(b, 0, 23, [('О Malvina', '', 'normal'), None, ('Программы', '>', 'normal'), ('Все программы…', '', 'normal'),
                       None, ('Файлы', '', 'normal'), ('Настройки…', '', 'normal')], w=160)
    return np.asarray(Image.fromarray(b[0:60, 0:260].clip(0, 255).astype(np.uint8)).resize((780, 180), Image.NEAREST)).astype(np.int32)


def main():
    OD.sheet('О6.4: много программ сразу, свои значки (800×600, 1:1)',
             [('Alt+Tab, 16 программ, A — сейчас: видно 7, что есть ещё — не видно', alt_a()),
              ('Alt+Tab, B: те же 7 ячеек, треугольники по краям (светлый — там есть ещё), «10 из 16»', alt_b()),
              ('Alt+Tab, C: ячейки меньше (значки 32), видно 10, плюс треугольники и «10 из 16»', alt_c()),
              ('Dock, 28 значков (16 закреплённых + запущенные), A — сейчас: не вошедшие не видны', dock_a()),
              ('Dock, B: не входит — значки 16, шаг 24 (до 31 значка), иначе как A', dock_b()),
              ('Dock, C: треугольники на концах, колесо / щелчок по ним сдвигает ряд', dock_c()),
              ('Свои значки: Терминал (с эскиза o4-dock) и «Программы» (сетка 3×3); 48 / 24 / 16', icons_screen()),
              ('Знак: заливка при открытом меню — сейчас вплотную (вверху), с отступом 8 (внизу, увеличено ×3)', sign_both())],
             ['Проверено в эмуляторе (tests/o6long): длинные меню и подменю «Программы» (40 штук) уже прокручиваются (правка 61); 16 программ — Dock вмещает.',
              'Больше 16 копий «Часов» не запускается: нет памяти (3,2 МБ SRAM), так что Dock переполняется только с закреплёнными (до 16) + запущенными.',
              'Предлагаю: Alt+Tab — B (вид тот же, видно, что есть ещё); Dock — B (проще, без новых кнопок); значки — оба; отступ у знака — 8.'],
             'o6-long.png')


def sign_both():
    b = OD.desk('Файлы', ())
    b[0:24] = 255
    b[60:240, 10:790] = sign(0)             # now: the name right after the fill
    b[330:510, 10:790] = sign(8)            # with 8 pixels between
    FR.text(b, OD.B, 13, 10, 40, 'сейчас', (255, 255, 255))
    FR.text(b, OD.B, 13, 10, 310, 'отступ 8', (255, 255, 255))
    return b


def emit_icons(root):
    """the approved icons (o6-long.png) as the programs' own 48 x 48 (mkmvx2 --icon; wm halves them for the Dock)"""
    icon('term', 48).save(os.path.join(root, 'sdk', 'apps', 'term', 'icon.png'))
    icon('apps', 48).save(os.path.join(root, 'sdk', 'apps', 'apps', 'icon.png'))


if __name__ == '__main__':
    if sys.argv[1:] == ['--icons']:
        emit_icons(os.path.join(HERE, '..', '..'))
    else:
        main()
