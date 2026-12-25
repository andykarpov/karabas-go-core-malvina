#!/usr/bin/env python3
"""О44 sketch for approval: the sign's menu «Программы» in groups (variant 1 + Б of PLAN):
    python3 docs/sketches/o44_groups.py  ->  docs/sketches/o44-groups.png   (halves of the screen, 1:1)
    python3 docs/sketches/o44_groups.py --c sdk/os/wm/groups.h  ->  the groups' icons 16 x 16 for wm (variant Б, approved 2026-12-23)"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o27_look as L     # noqa: E402
import b19_menu as B19   # noqa: E402  (the folder's icon: the one wm has now)

OD, DS, FR = L.OD, L.DS, L.FR
MW = 240
ROOT = {'files': 'Файлы', 'term': 'Терминал', 'settings': 'Настройки', 'catalog': 'Каталог программ'}
NET = {'burrow': 'Норка', 'irc': 'Чат IRC'}
MEDIA = {'audius': 'Audius', 'play': 'Проигрыватель', 'view': 'Просмотр', 'paint': 'Рисовалка'}
UTIL = {'notepad': 'Блокнот', 'calc': 'Калькулятор', 'clock': 'Часы', 'charmap': 'Таблица символов', 'screenshot': 'Снимок экрана',
        'monitor': 'Системный монитор', 'devices': 'Проверка устройств', 'mc': 'Commander'}
GAMES = {'nardy': 'Длинные нарды', 'gomoku': 'Гомоку', 'durak': 'Дурак', 'cards': 'Косынка', 'tictac': 'Крестики-нолики',
         'workshop': 'Мастерская Мальвины', 'ships': 'Морской бой', 'fifteen': 'Пятнашки', 'mines': 'Сапёр', 'corners': 'Уголки',
         'chess': 'Шахматы', 'checkers': 'Шашки'}
GROUPS = [('games', 'Игры'), ('net', 'Интернет'), ('media', 'Мультимедиа'), ('util', 'Утилиты')]


def own(kind, n=16):
    """variant Б: a group's own icon, drawn at 8 x and made small"""
    k = 8
    im = Image.new('RGBA', (16 * k, 16 * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * k for c in v]
    if kind == 'net':                   # a globe
        d.ellipse(P(1, 1, 15, 15), fill=(58, 128, 214, 255), outline=(30, 78, 150, 255), width=k)
        w = (226, 238, 252, 255)
        d.ellipse(P(5, 1, 11, 15), outline=w, width=k)
        d.line(P(2, 8, 14, 8), fill=w, width=k)
        d.line(P(8, 2, 8, 14), fill=w, width=k)
    elif kind == 'media':               # two notes
        c = (206, 62, 120, 255)
        d.ellipse(P(1, 10.5, 6, 14.5), fill=c)
        d.ellipse(P(9, 9, 14, 13), fill=c)
        d.rectangle(P(4.6, 3, 6, 12.5), fill=c)
        d.rectangle(P(12.6, 1.5, 14, 11), fill=c)
        d.polygon(P(4.6, 3, 14, 1.2, 14, 4.4, 4.6, 6.2), fill=c)
    elif kind == 'util':                # a spanner
        c = (112, 122, 138, 255)
        d.line(P(4, 12.4, 10.5, 5.6), fill=c, width=int(3.2 * k))
        d.ellipse(P(7.5, 1, 15, 8.5), fill=c)
        d.polygon(P(11, 5, 13.2, 0, 16, 0, 16, 3), fill=(0, 0, 0, 0))
        d.ellipse(P(1.4, 10.4, 6, 15), fill=c)
        d.ellipse(P(2.9, 11.9, 4.5, 13.5), fill=(250, 250, 251, 255))
    elif kind == 'demos':               # О57.10: a screen with coloured bars
        d.rounded_rectangle(P(0.5, 1.5, 15.5, 12.5), radius=2 * k, fill=(38, 34, 72, 255))
        for i, c in enumerate(((255, 86, 110, 255), (255, 206, 72, 255), (84, 214, 150, 255), (96, 168, 255, 255))):
            d.line(P(2, 3.6 + 2.2 * i, 6, 2.9 + 2.2 * i, 10, 4.3 + 2.2 * i, 14, 3.6 + 2.2 * i), fill=c, width=int(1.5 * k))
        d.rectangle(P(5, 13.4, 11, 14.8), fill=(38, 34, 72, 255))
    else:                               # a gamepad
        c = (92, 84, 178, 255)
        d.rounded_rectangle(P(0.5, 4, 15.5, 12), radius=4 * k, fill=c)
        w = (240, 240, 250, 255)
        d.rectangle(P(2.8, 7.4, 6.6, 8.6), fill=w)
        d.rectangle(P(4.1, 6.1, 5.3, 9.9), fill=w)
        d.ellipse(P(9.2, 8, 11, 9.8), fill=w)
        d.ellipse(P(11.6, 6, 13.4, 7.8), fill=w)
    return im.resize((n, n), Image.LANCZOS)


OUT = {'daw': 'sdk/packages/malvina-daw/icon.png', 'workshop': 'sdk/ext/malvina-workshop/icon.png'}


def pic(k):
    if k not in OUT:
        return L.A26.ic(k, 16)
    im = Image.open(os.path.join(HERE, '..', '..', OUT[k])).convert('RGBA')
    return DS.to4444(im.resize((16, 16), Image.LANCZOS))


def by_name(d):                         # as wm: strcmp of the UTF-8 names
    return sorted(d.items(), key=lambda p: p[1].encode())


def progs(d, hot=None):
    return [(n, '', 'hover' if k == hot else 'normal', pic(k)) for k, n in by_name(d)]


def groups(which, icons, hot=None):
    return [(n, '>', 'hover' if k == hot else 'normal', DS.to4444(own(k) if icons else B19.folder(16))) for k, n in GROUPS if k in which]


def half(head, rows, hot):
    """the left half of the screen with the menu; hot: the row under the pointer"""
    b = L.desk()
    L.topbar(b, 'Malvina', ())
    OD.menu(b, 0, 23, [(head, '<', 'normal'), None] + rows, w=MW)
    L.arrow(b, 150, 23 + 4 + 24 + 8 + 24 * hot + 12)
    return b[:, :397]


def pair(a, b):
    return np.concatenate([a, np.full((600, 6, 3), 255, a.dtype), b], 1)


def main():
    every = {**ROOT, **NET, **MEDIA, **UTIL}
    allg = ('games', 'net', 'media', 'util')
    now = half('Программы', groups(('games',), 0) + progs(every, 'mc'), 2)
    new = half('Программы', groups(allg, 0, 'media') + progs(ROOT), 2)
    own_ = half('Программы', groups(allg, 1, 'media') + progs(ROOT), 2)
    net = half('Интернет', progs(NET, 'irc'), 1)
    media = half('Мультимедиа', progs({**MEDIA, 'daw': 'Malvina DAW'}, 'play'), 2)
    util = half('Утилиты', progs(UTIL, 'notepad'), 1)
    games = half('Игры', progs(GAMES, 'gomoku'), 0)
    old = {k: v for k, v in every.items() if k != 'mc'}
    trans = half('Программы', groups(('games', 'util'), 0, 'util') + progs(old), 1)
    OD.sheet('О44: «Программы» по группам (левые половины экрана 800×600, 1:1)',
             [('1: сейчас, 19 строк          |          2: станет, 8 строк. Значки групп, вариант А: папка, как у «Игр»', pair(now, new)),
              ('3: то же, значки групп, вариант Б: у каждой свой          |          4: «Интернет»', pair(own_, net)),
              ('5: «Мультимедиа» (Malvina DAW — если поставлена из каталога)          |          6: «Утилиты»', pair(media, util)),
              ('7: «Игры», как сейчас          |          8: переход: система обновлена, программы ещё нет', pair(games, trans))],
             ['Группы первыми, по алфавиту; за ними программы без группы. Подменю открывается на месте меню, как «Игры» сейчас. Пустая группа не видна.',
              'Группа записана в самой программе. Файлы остаются на своих местах: Dock, автозапуск и ярлыки не меняются.',
              'Кадр 8: Commander обновляется вместе с системой, остальные 13 программ образа и Malvina DAW — своими обновлениями в «Каталоге» («Обновить всё»).',
              'Папка главнее: программа из папки (Programs/Games, своя папка) видна в её подменю, какая бы группа в ней ни была записана.',
              'Чужая или старая программа без группы — в общем списке. Фильтр в «Каталоге программ» в этой фазе не меняется.'],
             'o44-groups.png')


def emit_c(path):
    out = ['/* generated by docs/sketches/o44_groups.py --c (the approved sketch o44-groups.png, icons Б): do not edit.',
           ' * ARGB4444, a pixel a 16-bit word: A R G B nibbles, rows of 16: Games, MVX2_G_* 1..3, Demos (О57.10). */',
           'static const uint16_t desk_group16[5][16 * 16] = {']
    for k in [k for k, _ in GROUPS] + ['demos']:
        a = np.asarray(own(k)).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out.append('\t{       /* %s */' % {'games': 'Games', 'net': 'Internet', 'media': 'Multimedia', 'util': 'Utilities', 'demos': 'Demos'}[k])
        out += ['\t' + ', '.join('0x%04X' % x for x in row) + ',' for row in v]
        out.append('\t},')
    out.append('};')
    with open(path, 'w') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
    else:
        main()
