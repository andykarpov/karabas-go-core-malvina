#!/usr/bin/env python3
"""О9.7 sketch for approval: the icon of «Commander» in /disk/Programs (the Terminal running mc), three variants,
in the approved look (o6_desk.py's desktop, «Программы» window, Dock):
    o97-commander.png   A: a dark screen with two panels in the terminal's theme A (cyan frames, as mc shows);
                        B: two blue NC-like panels; C: the Terminal's icon with two panels instead of the prompt
    python3 docs/sketches/o97_commander.py  ->  docs/sketches/o97-commander.png
    python3 docs/sketches/o97_commander.py --icon A|B|C  ->  sdk/apps/mc/icon.png (after the choice)
"""
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o6_long as OL     # noqa: E402

OL_ = (20, 24, 30, 255)
CYAN, YEL, DARK, BLUE, WHITE = (0x5C, 0xC0, 0xC8, 255), (0xE0, 0xB8, 0x5C, 255), (0x1E, 0x22, 0x28, 255), (0x24, 0x40, 0x7C, 255), (0xEC, 0xEE, 0xF2, 255)


def cmd_icon(var, n):
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 32 for c in v]
    w = max(1, int(1.2 * S * n / 32))
    lw = max(1, int(1.1 * S * n / 32))
    if var in ('A', 'C'):
        d.rounded_rectangle(P(3, 5, 29, 27), radius=3 * S * n / 32, fill=(30, 34, 40, 255), outline=OL_, width=w)
        top = 8 if var == 'A' else 8
        for x0 in (6, 16.5):
            d.rectangle(P(x0, top, x0 + 9.5, 23), outline=CYAN, width=lw)
            for k, y in enumerate((12, 15, 18)):
                col = YEL if (x0 == 6 and k == 1) else (0xD0, 0xD4, 0xDA, 255)
                if var == 'A' and x0 == 6 and k == 1:
                    d.rectangle(P(x0 + 1.5, y - 1.2, x0 + 8, y + 1.2), fill=(0x6C, 0x9C, 0xE8, 255))
                    col = WHITE
                d.line(P(x0 + 2.2, y, x0 + 7.3 - (k % 2) * 1.5, y), fill=col, width=lw)
        if var == 'A':
            for k in range(5):
                d.rectangle(P(6 + k * 4.2, 24.6, 8.6 + k * 4.2, 25.8), fill=CYAN)
    else:
        d.rounded_rectangle(P(3, 5, 29, 27), radius=3 * S * n / 32, fill=BLUE, outline=OL_, width=w)
        for x0 in (5.5, 16.5):
            d.rectangle(P(x0, 7.5, x0 + 10, 24.5), outline=CYAN, width=lw)
            d.rectangle(P(x0 + 1.2, 8.7, x0 + 8.8, 23.3), outline=CYAN, width=max(1, lw // 2))
            for k, y in enumerate((12, 15, 18)):
                d.line(P(x0 + 3, y, x0 + 7.5 - (k % 2) * 1.5, y), fill=(0xFF, 0xD8, 0x7C, 255) if k == 0 else (0xD0, 0xD4, 0xDA, 255), width=lw)
        d.rectangle(P(7, 14, 14.5, 16), fill=(0x5C, 0xC0, 0xC8, 255))
    return im.resize((n, n), Image.LANCZOS)


def icon(var, n):
    return DS.to4444(cmd_icon(var, n))


def screen(var):
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], ['term'])
    cx, cy, cw, ch = OD.win(b, 173, 128, 454, 304, 'Программы', True, ('close',))
    cells = [('files', 'Файлы'), ('term', 'Терминал'), ('cmd', 'Commander'), ('apps', 'Программы')]
    for k, (kind, name) in enumerate(cells):
        x = cx + 18 + k * 106
        if kind == 'cmd':
            TK.rect(b, x, cy + 16, 102, 88, OD.ACC_L)
        DS.put(b, icon(var, 48) if kind == 'cmd' else OL.icon(kind, 48), x + 27, cy + 26)
        TK.label(b, x + (102 - FR.width(OD.R, 13, name)) // 2, cy + 92, name, OD.TXT)
    TK.rect(b, 20, 460, 330, 84, (246, 247, 249))
    x = 32
    for k, n in enumerate((48, 24, 16)):
        DS.put(b, icon(var, n), x, 470 + (48 - n) // 2)
        x += n + 14
    x += 20
    for n in (48, 24):
        DS.put(b, OL.icon('term', n), x, 470 + (48 - n) // 2)
        x += n + 14
    FR.text(b, OD.R, 12, 32, 528, f'Commander ({var}): 48 24 16     рядом Терминал', OD.TXT)
    return b


def main():
    OD.sheet('О9.7: значок «Commander» в /disk/Programs (Терминал с mc), 800×600, 1:1',
             [('A: тёмный экран, панели в цветах темы терминала, выделенная строка, клавиши', screen('A')),
              ('B: синие панели в духе Norton Commander', screen('B')),
              ('C: как значок Терминала, вместо приглашения — две панели (без выделения и клавиш)', screen('C'))],
             ['«Commander» запускает Терминал с mc (окно — Терминал, имя в строке сверху — Commander), mc есть и в /disk/System/Bin для оболочки.',
              'Значок 48×48, Dock берёт его половину; 16 — в «Файлах».',
              'Предлагаю A: тот же тёмный экран, что у Терминала, и видно, что внутри — mc в его настоящих цветах.'],
             'o97-commander.png')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--icon']:
        icon(sys.argv[2], 48).save(os.path.join(HERE, '..', '..', 'sdk', 'apps', 'mc', 'icon.png'))
    else:
        main()
