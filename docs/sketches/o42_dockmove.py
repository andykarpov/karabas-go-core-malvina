#!/usr/bin/env python3
"""О42 sketch for approval: the Dock's icons moved by the mouse and from their menu:
    python3 docs/sketches/o42_dockmove.py  ->  docs/sketches/o42-dockmove.png   (parts of the screen, 2:1)"""
import os
import sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o27_look as L    # noqa: E402

OD, DS, DK, FR, TK = L.OD, L.DS, L.DK, L.FR, L.TK
W, H, M, G, T = 800, 600, 8, 8, 32
PINS = ['files', 'term', 'notepad', 'paint', 'calc', 'play', 'settings']
RUN = ('files', 'notepad', 'clock')


def spot(n, side, k):
    """the icon's corner in cell k of n (the trash: the last one)"""
    ln = M + T * n + G + M
    t = M + T * k + (G if k == n - 1 else 0)
    return ((W - ln) // 2 + t + 4, H - T - 4 + 3) if side == 'bottom' else (4 + 4, 24 + (H - 24 - ln) // 2 + t + 4)


def dock(b, items, side='bottom'):
    """items: names, None: the free cell the carried icon would take"""
    n = len(items) + 1
    ln = M + T * n + G + M
    x0, y0, w, h = ((W - ln) // 2, H - T - 4, ln, T) if side == 'bottom' else (4, 24 + (H - 24 - ln) // 2, T, ln)
    for j in range(y0, y0 + h):
        a = 1 if j in (y0, y0 + h - 1) else 0
        b[j, x0 + a:x0 + w - a] = (b[j, x0 + a:x0 + w - a] * 110 + np.array(DS.DOCK) * 146) >> 8
    b[y0, x0 + 1:x0 + w - 1] = DS.LINE
    for k, i in enumerate(items + ['trash']):
        x, y = spot(n, side, k)
        if i is None:
            continue
        L.put(b, DS.to4444(DK.small(DK.icon('trash'), 24)) if i == 'trash' else L.A26.ic(i, 24), x, y)
        if i in RUN:
            if side == 'bottom':
                b[y0 + 27:y0 + 29, x + 10:x + 14] = DS.DOT
            else:
                b[y + 10:y + 14, x0 + 1:x0 + 3] = DS.DOT
    t = M + T * (n - 1) + G // 2
    if side == 'bottom':
        b[y0 + 6:y0 + T - 6, x0 + t] = DS.LINE
    else:
        b[y0 + t, x0 + 6:x0 + T - 6] = DS.LINE


def tip(b, x, y, s):
    w = FR.width(L.R, 12, s) + 12
    FR.rect(b, x, y, w, 20, (120, 128, 140))
    FR.rect(b, x + 1, y + 1, w - 2, 18, (250, 250, 220))
    FR.text(b, L.R, 12, x + 6, y + 14, s, L.TXT)


def cut(b, side='bottom'):
    """400 x 300 of it, twice as large"""
    x, y = (200, 300) if side == 'bottom' else (0, 150)
    return b[y:y + 300, x:x + 400].repeat(2, 0).repeat(2, 1)


def scene(items, held=None, at=None, side='bottom', ptr=None, label=None):
    b = L.desk()
    dock(b, items, side)
    if held:
        L.put(b, L.A26.ic(held, 24), at[0] - 12, at[1] - 12)
        ptr = at
    if label:
        tip(b, at[0] + 18, at[1] - 26, label)
    if ptr:                             # the arrow's tip a little off the middle: the icon is seen
        L.arrow(b, ptr[0] + 5, ptr[1] + 5)
    return cut(b, side)


def mid(n, k, side='bottom'):
    x, y = spot(n, side, k)
    return x + 12, y + 12


def menu(items, k, side, words, off=()):
    b = L.desk()
    dock(b, items, side)
    rows = [('Новое окно', '', 'normal'), ('Закреплён в Dock', '', 'checked'), ('Запускать при старте', '', 'normal'),
            ('Закрыть все окна', '', 'normal' if items[k] in RUN else 'disabled'), None] + \
           [(s, '', 'disabled' if j in off else 'hover' if j == 1 else 'normal') for j, s in enumerate(words)]
    h = 24 * 7 + 8 + 8
    x, y = spot(len(items) + 1, side, k)
    mx, my = (x - 4, H - 36 - 4 - h) if side == 'bottom' else (4 + T + 4, y - 4)
    OD.menu(b, mx, my, rows, w=210)
    L.arrow(b, mx + 120, my + 4 + 24 * 4 + 8 + 24 + 12)
    return cut(b, side)


def main():
    n = len(PINS) + 1
    a = [p for p in PINS if p != 'paint']
    gap = a[:5] + [None] + a[5:]
    done = a[:5] + ['paint'] + a[5:]
    empty = [None if p == 'paint' else p for p in PINS]
    x, y = mid(n, 5)
    run = PINS + ['clock']
    rx, ry = mid(n + 1, 2)
    side = a[:1] + [None] + a[1:]
    sx, sy = mid(n, 1, 'left')
    OD.sheet('О42: двигать значки в Dock (части экрана, 2:1)',
             [('1: как сейчас; нажали на «Рисовалку» и не отпускаем', scene(PINS, ptr=mid(n, 3))),
              ('2: повели вправо: значок едет за указателем, соседи сдвинулись, место свободно', scene(gap, 'paint', (x + 5, y - 9))),
              ('3: отпустили: «Рисовалка» на новом месте, порядок записан', scene(done, ptr=(x + 5, y - 2))),
              ('4: «Часы» запущены, но не закреплены: перенесли к закреплённым — закрепились',
               scene(PINS[:2] + [None] + PINS[2:], 'clock', (rx - 3, ry - 9))),
              ('5, вариант А: увели далеко от Dock — его место ждёт; отпустили — значок вернулся', scene(empty, 'paint', (430, 440))),
              ('5, вариант Б: то же, но место закрылось; отпустили — откреплён', scene(a, 'paint', (430, 440), label='Убрать из Dock')),
              ('6: Dock сбоку: так же, вверх и вниз', scene(side, 'paint', (sx + 9, sy + 4), 'left')),
              ('7: меню значка: три новые строки внизу', menu(PINS, 3, 'bottom', ('Сдвинуть влево', 'Сдвинуть вправо', 'В начало'))),
              ('8: меню у Dock сбоку; у первого значка «вверх» и «в начало» серые',
               menu(PINS, 0, 'left', ('Сдвинуть вверх', 'Сдвинуть вниз', 'В начало'), (0, 2)))],
             ['Щелчок (открыть, поднять окно) теперь срабатывает, когда кнопку отпустили; перенос начинается после сдвига на 5 точек.',
              'Соседи раздвигаются плавно, ~0,1 с. Esc во время переноса — значок возвращается, ничего не меняется.',
              'Корзина не двигается. Закреплённые всегда стоят перед незакреплёнными; у незакреплённых строки «Сдвинуть» серые.'],
             'o42-dockmove.png')


if __name__ == '__main__':
    main()
