#!/usr/bin/env python3
"""Б1.9 sketch: the sign's menu with the games in «Игры» (a folder /disk/Programs/Games), the Dock with Блокнот and
Монитор, «Все программы…». The programs' own icons (sdk/apps/*/icon.png).
    python3 b19_menu.py  ->  b19-menu.png
    python3 b19_menu.py --c ../../sdk/os/wm/folder.h  ->  the folder's icon 16 x 16 for wm (committed)"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD        # noqa: E402
import o4_frame as FR       # noqa: E402
import o4_toolkit as TK     # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_desk as DK        # noqa: E402

APPS = os.path.join(HERE, '..', '..', 'sdk', 'apps')
ICON = {'files': 'files', 'term': 'term', 'commander': 'mc', 'notepad': 'notepad', 'paint': 'paint', 'monitor': 'monitor',
        'settings': 'settings', 'calc': 'calc', 'clock': 'clock', 'view': 'view', 'play': 'play', 'charmap': 'charmap',
        'shot': 'screenshot', 'mines': 'mines', 'cards': 'cards', 'fifteen': 'fifteen'}


def folder(n):
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 16 for c in v]
    d.rounded_rectangle(P(1, 3, 7, 6), radius=S, fill=(214, 160, 40, 255))
    d.rounded_rectangle(P(1, 4.5, 15, 14), radius=S, fill=(240, 190, 60, 255), outline=(180, 130, 30, 255), width=S // 2)
    return im.resize((n, n), Image.LANCZOS)


def icon(kind, n):
    if kind == 'games':
        return folder(n)
    return Image.open(os.path.join(APPS, ICON[kind], 'icon.png')).convert('RGBA').resize((n, n), Image.LANCZOS)


OD.prog_icon = icon
PROGS = [('calc', 'Калькулятор'), ('commander', 'Commander'), ('notepad', 'Блокнот'), ('play', 'Проигрыватель'),
         ('view', 'Просмотр'), ('paint', 'Рисовалка'), ('settings', 'Настройки'), ('monitor', 'Системный монитор'),
         ('shot', 'Снимок экрана'), ('charmap', 'Таблица символов'), ('term', 'Терминал'), ('files', 'Файлы'),
         ('clock', 'Часы')]
PROGS.sort(key=lambda p: p[1].lower())
GAMES = [('cards', 'Косынка'), ('fifteen', 'Пятнашки'), ('mines', 'Сапёр')]
PINNED = ['files', 'term', 'commander', 'notepad', 'paint', 'monitor', 'settings']


def dock(b, running):
    """the Dock: pinned programs (a dot: running), running ones not pinned, the line, the trash (as OD.dock, own icons)"""
    W, H = b.shape[1], b.shape[0]
    pitch, n = 32, 24
    icons = [(k, k in running) for k in PINNED] + [(k, True) for k in running if k not in PINNED]
    w = 8 + pitch * (len(icons) + 1) + 8 + 8
    x0, y0 = (W - w) // 2, H - 36
    TK.rect(b, x0, y0, w, 36, (24, 28, 36))
    TK.rect(b, x0, y0, w, 1, (70, 78, 92))
    x = x0 + 8
    for k, on in icons:
        DS.put(b, icon(k, n), x + 4, y0 + 4)
        if on:
            TK.rect(b, x + 14, y0 + 31, 4, 2, (220, 224, 232))
        x += pitch
    TK.rect(b, x + 4, y0 + 8, 1, 20, (90, 98, 112))
    DS.put(b, DK.small(DK.icon('trash'), n), x + 12, y0 + 4)


def base(prog, menus=('Файл', 'Правка', 'Вид', 'Справка'), running=()):
    b = OD.desk(prog, menus)
    dock(b, list(running))
    return b


def cell_a():
    b = base('Терминал', running=('term',))
    cx, cy, cw, ch = OD.win(b, 300, 120, 440, 260, 'Терминал', False)
    TK.rect(b, cx, cy, cw, ch, (12, 16, 20))
    OD.topbar(b, 'Терминал', ('Файл', 'Правка', 'Вид', 'Справка'), logo_open=True)
    items = [('Программы', '<', 'normal'), None, ('Игры', '>', 'hover', icon('games', 16))] + \
            [(n, '', 'normal', icon(k, 16)) for k, n in PROGS]
    OD.menu(b, 0, 23, items, w=240)
    OD.CU.show(b, OD.ARROW, 130, 23 + 4 + 24 + 8 + 12)
    return b


def cell_b():
    b = base('Терминал', running=('term',))
    cx, cy, cw, ch = OD.win(b, 300, 120, 440, 260, 'Терминал', False)
    TK.rect(b, cx, cy, cw, ch, (12, 16, 20))
    OD.topbar(b, 'Терминал', ('Файл', 'Правка', 'Вид', 'Справка'), logo_open=True)
    items = [('Игры', '<', 'normal'), None] + [(n, '', 'hover' if k == 'cards' else 'normal', icon(k, 16)) for k, n in GAMES]
    OD.menu(b, 0, 23, items, w=240)
    OD.CU.show(b, OD.ARROW, 120, 23 + 4 + 24 + 8 + 12)
    return b


def cell_c():
    b = base('Программы', ('Файл', 'Вид'), running=('term', 'monitor'))
    allp = sorted(PROGS + GAMES, key=lambda p: p[1].lower())
    cols, rows = 4, (len(allp) + 3) // 4
    cx, cy, cw, ch = OD.win(b, 150, 34, 456, 16 + rows * 96 + 44 + 26, 'Программы', True, buttons=('close',))
    for k, (kd, n) in enumerate(allp):
        x, y = cx + 16 + (k % cols) * 106, cy + 16 + (k // cols) * 96
        if kd == 'cards':
            TK.rect(b, x + 2, y, 102, 88, (206, 218, 238))
            TK.frame(b, x + 2, y, 102, 88, OD.ACC_L)
        DS.put(b, icon(kd, 48), x + 29, y + 10)
        n2 = n if FR.width(OD.R, 13, n) <= 100 else n.split(' ')[0] + '…'
        tw = FR.width(OD.R, 13, n2)
        TK.label(b, x + 53 - tw // 2, y + 76, n2, OD.TXT)
    TK.rect(b, cx, cy + ch - 44, cw, 1, (214, 218, 224))
    TK.label(b, cx + 16, cy + ch - 17, 'Двойной щелчок или Enter — запуск', OD.OFF)
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    return b


def main():
    cells = [('A: меню знака → «Программы»: папка «Игры» первой, потом программы по имени', cell_a()),
             ('B: «Игры» на месте меню (‹ Игры — назад), как «Программы»', cell_b()),
             ('C: «Все программы…»: все вместе, игры тоже (по имени); Dock: + Блокнот, Монитор', cell_c())]
    H, W = cells[0][1].shape[:2]
    canvas = Image.new('RGB', (2 * W + 30, 2 * (H + 34) + 70), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    from PIL import ImageFont
    try:
        ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 15)
    except OSError:
        ui = ImageFont.load_default()
    for i, (cap, s) in enumerate(cells):
        x, y = 10 + (i % 2) * (W + 10), 10 + (i // 2) * (H + 34)
        d.text((x, y), cap, font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(s.clip(0, 255).astype(np.uint8)), (x, y + 22))
    notes = ['Игры лежат в /disk/Programs/Games; подпапка /disk/Programs — подменю с её именем (Games → «Игры» по каталогу wm).',
             'Меню wm получает третий уровень: подменю внутри подменю, тоже на месте меню; Esc / ← / ‹ — на уровень выше.']
    yy = 10 + (H + 34) + 22
    for i, t in enumerate(notes):
        import textwrap
        lines = textwrap.wrap(t, 64)
        for ln in lines:
            d.text((W + 20, yy), ln, font=ui, fill=(40, 40, 40))
            yy += 22
        yy += 10
    canvas.save(os.path.join(HERE, 'b19-menu.png'))


def emit_c(path):
    """the folder of sketch A (a submenu of «Программы»), 16 x 16 ARGB4444 (each channel >> 4)"""
    a = np.asarray(folder(16)).astype(np.int32) >> 4
    v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    out = ['/* generated by docs/sketches/b19_menu.py --c (the approved sketch b19-menu.png A): do not edit.',
           ' * ARGB4444, a pixel a 16-bit word: A R G B nibbles, rows of 16. */',
           'static const uint16_t desk_folder16[16 * 16] = {']
    for y in range(16):
        out.append('\t' + ', '.join('0x%04X' % x for x in v[y]) + ',')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
    else:
        main()
