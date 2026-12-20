#!/usr/bin/env python3
"""О26 sketch for approval: the title buttons of a window that cannot be maximised; «Настройки» → «Автозапуск»:
    python3 docs/sketches/o26_autostart.py  ->  docs/sketches/o26-autostart.png"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402

TK, FR, DS, DK = OD.TK, OD.FR, OD.DS, OD.DK
R, B, TXT, ACC, LINE, WHITE = FR.REG, FR.BOLD, TK.TXT, TK.ACC, TK.LINE, (255, 255, 255)
DIM, OFF = (110, 116, 126), OD.OFF
APPS = os.path.join(HERE, '../../sdk/apps')
PAGES = [('settings', 'Язык и клавиатура'), ('clock', 'Дата и время'), ('play', 'Звук'), ('audius', 'Сеть'), ('start', 'Автозапуск'), ('settings', 'О системе')]


def start_icon(n):
    """a green arrow in a ring: the page «Автозапуск»"""
    S = 8 * n // 16
    im = Image.new('RGBA', (16 * S, 16 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse([S, S, 15 * S, 15 * S], fill=(40, 150, 80, 255), outline=(20, 70, 40, 255), width=S)
    d.polygon([(6.2 * S, 4.4 * S), (6.2 * S, 11.6 * S), (12 * S, 8 * S)], fill=(255, 255, 255, 255))
    return im.resize((n, n), Image.LANCZOS)


def ic(kind, n):
    if kind == 'start':
        return DS.to4444(start_icon(n))
    p = os.path.join(APPS, kind, 'icon.png')
    return DS.to4444(Image.open(p).convert('RGBA').resize((n, n), Image.LANCZOS)) if os.path.exists(p) else OD.prog_icon(kind, n)


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: ic(kind, n) if os.path.exists(os.path.join(APPS, kind, 'icon.png')) else _prev(kind, n)


def small_win(b, x, y, title, how, focus, hover=False):
    """a Calculator-like window, the maximise button: 'no' hidden, 'grey' dimmed, 'now' as today"""
    cx, cy, cw, ch = OD.win(b, x, y, 330, 130, title, focus, ('min', 'close') if how == 'no' else ('min', 'max', 'close'))
    bx = x + 330 - 1 - 48
    if how == 'grey':
        bar, icon = (DK.STB['bar'], DK.STB['icon']) if focus else (DK.STB['bar_off'], DK.STB['icon_off'])
        TK.rect(b, bx, y + 1, 24, 24, bar)
        dim = tuple((2 * p + q) // 3 for p, q in zip(bar, icon))
        FR.put(b, FR.icon('max', dim), bx + 4, y + 5)
    return cx, cy


def cell_buttons():
    b = OD.desk('Калькулятор', ())
    OD.topbar(b, 'Калькулятор', ('Правка', 'Вид', 'Справка'))
    OD.dock(b, ['files', 'term', 'settings'], ['calc'])
    for k, (how, cap, l1, l2) in enumerate((
            ('now', 'Сейчас', 'Квадратик есть, но нажатие', 'ничего не делает'),
            ('no', 'A: спрятать (предлагаю)', 'Остаются «свернуть» и «закрыть»,', 'названию больше места'),
            ('grey', 'B: заглушить', 'Квадратик бледный, под мышью', 'не подсвечивается'))):
        y = 44 + 168 * k
        for j, focus in enumerate((True, False)):
            cx, cy = small_win(b, 40 + 380 * j, y, cap, how, focus)
            TK.label(b, cx + 16, cy + 34, l1 if focus else 'То же окно без фокуса')
            if focus:
                TK.label(b, cx + 16, cy + 54, l2)
    return b


def page(b=None):
    b = OD.desk('Настройки', ('Файл', 'Справка'), sd2=True)
    OD.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = OD.win(b, 60, 50, 660, 440, 'Настройки — Автозапуск', True, ('min', 'close'))
    TK.rect(b, cx, cy, 170, ch, OD.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    for k, (i, n) in enumerate(PAGES):
        yy = cy + 8 + 24 * k
        if k == 4:
            TK.rect(b, cx + 4, yy, 161, 22, ACC)
        DS.put(b, ic(i, 16), cx + 10, yy + 3)
        TK.label(b, cx + 32, yy + 16, n, WHITE if k == 4 else TXT)
    TK.label(b, cx + 190, cy + 30, 'Автозапуск', TXT, B)
    return b, cx + 190, cy + 50, cw - 210, ch


def rows(b, x, y, w, h, items, sel):
    TK.rect(b, x, y, w, h, WHITE)
    for k, (i, n, note) in enumerate(items):
        yy = y + 1 + 24 * k
        on = k == sel
        if on:
            TK.rect(b, x + 1, yy, w - 2, 24, ACC)
        if i:
            DS.put(b, ic(i, 16), x + 8, yy + 4)
        TK.label(b, x + 32, yy + 17, n, WHITE if on else OFF if note else TXT)
        if note:
            TK.label(b, x + w - 10 - FR.width(R, 13, note), yy + 17, note, OFF)
    TK.frame(b, x, y, w, h, LINE, cut=False)


def cell_page(items, sel):
    b, x, y, w, h = page()
    TK.label(b, x, y + 12, 'Открывать при старте системы, сверху вниз:')
    rows(b, x, y + 24, 310, 194, items, sel)
    if not items:
        TK.label(b, x + 66, y + 124, 'Ничего: пустой рабочий стол', OFF)
    bx = x + 322
    st = 'normal' if items else 'disabled'
    TK.button(b, bx, y + 24, 116, 'Добавить…', 'normal', True, default=not items)
    TK.button(b, bx, y + 58, 116, 'Убрать', st, True)
    TK.button(b, bx, y + 106, 116, 'Выше', 'normal' if sel > 0 else 'disabled', True)
    TK.button(b, bx, y + 140, 116, 'Ниже', 'normal' if items and sel < len(items) - 1 else 'disabled', True)
    TK.label(b, x, y + 246, 'Изменения — сразу, сработают при следующем старте.', DIM)
    TK.label(b, x, y + 264, 'Добавить можно и в Dock: правая кнопка на значке программы.', DIM)
    TK.label(b, x, y + 282, 'В безопасном режиме автозапуска нет.', DIM)
    OD.topbar(b, 'Настройки', ('Файл', 'Справка'))
    return b


SET = [('term', 'Терминал', ''), ('monitor', 'Монитор системы', ''), ('irc', 'IRC', ''), (None, 'Gomoku2.mvx', 'файла нет')]


def cell_add():
    b = cell_page(SET, 1)
    aw, ah = 340, 330
    ax, ay = 220, 100
    cx, cy, cw, ch = OD.win(b, ax, ay, aw, ah, 'Добавить в автозапуск', True, ('close',))
    lst = [('audius', 'Audius', ''), ('notepad', 'Блокнот', ''), ('calc', 'Калькулятор', ''), ('catalog', 'Каталог программ', ''),
           ('screenshot', 'Снимок экрана', ''), ('files', 'Файлы', ''), ('clock', 'Часы', ''), ('mc', 'Commander', ''), ('play', 'Проигрыватель', '')]
    rows(b, cx + 14, cy + 14, cw - 28, 218, sorted(lst, key=lambda r: (r[1][0] < 'А', r[1])), 2)
    TK.scrollbar(b, cx + cw - 29, cy + 15, 216, 0, 110, True)
    TK.button(b, cx + cw - 14 - 110, cy + ch - 40, 110, 'Добавить', 'normal', True, default=True)
    TK.button(b, cx + cw - 14 - 110 - 110, cy + ch - 40, 100, 'Отмена', 'normal', True)
    return b


def cell_dock():
    b = OD.desk('Монитор системы', ())
    OD.topbar(b, 'Монитор системы', ('Файл', 'Вид', 'Справка'))
    pos, y = OD.dock(b, ['files', 'term', 'settings'], ['monitor'])
    items = [('Новое окно', '', 'normal'), ('Закреплён в Dock', '', 'normal'), ('Запускать при старте', '', 'checked'),
             ('Закрыть все окна', '', 'normal')]
    OD.menu(b, pos['monitor'] - 16, y - 4 - 104, items, w=210)
    return b


def main():
    OD.sheet('О26: кнопки окна и автозапуск (800×600, 1:1)',
             [('1: окно, которое нельзя развернуть — сейчас и два варианта', cell_buttons()),
              ('2: «Настройки» → «Автозапуск», новая страница', cell_page(SET, 1)),
              ('3: «Добавить…» — список установленных программ', cell_add()),
              ('4: правая кнопка на значке в Dock: новая строка «Запускать при старте»', cell_dock()),
              ('5: список пуст — система стартует с пустым рабочим столом', cell_page([], -1))],
             ['Диалоги, как сейчас, только с «закрыть». Двойной щелчок по заголовку такого окна по-прежнему ничего не делает.',
              'Список хранится на SD2 рядом с остальными настройками и переживает новый образ системы.',
              'Программа без файла остаётся в списке серой и при старте пропускается.'],
             'o26-autostart.png')


def emit_icon(path):
    """the page's 16 x 16 (sdk/apps/settings/aicon.h, committed)"""
    a = np.asarray(ic('start', 16).convert('RGBA')).astype(np.int32) >> 4
    v = (a[..., 3] << 12 | a[..., 0] << 8 | a[..., 1] << 4 | a[..., 2]).flatten()
    rows = ['\t' + ', '.join('0x%04X' % int(x) for x in v[k:k + 16]) + ',' for k in range(0, 256, 16)]
    open(path, 'w').write('/* generated by docs/sketches/o26_autostart.py --icon (the approved sketch o26-autostart.png): do not edit.\n'
                          ' * ARGB4444: the page «Автозапуск», 16 */\nstatic const uint16_t aicon16[16 * 16] = {\n' + '\n'.join(rows) + '\n};\n')


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == '--icon':
        emit_icon(sys.argv[2])
    else:
        main()
