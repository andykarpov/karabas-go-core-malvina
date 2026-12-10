#!/usr/bin/env python3
"""О9.6 · Malvina Commander: F9's menus and F2's user menu (o96-menu.png), on o9_mc.py's grid and theme A.
The bar comes only with F9 (decided 2026-12-09) over the panels' top row; a menu: A3's look (a single frame on light
grey, the chosen item white on blue); '•' marks what is on (the terminal's font has no tick)."""
import os
from PIL import Image, ImageDraw
from o9_mc import base, menubar, dialog, label, UI, UIR, HERE, Scr, MENUS

ITEMS = {
    'Левая': [('•По имени', 'Ctrl+F3'), (' По расширению', 'Ctrl+F4'), (' По времени', 'Ctrl+F5'), (' По размеру', 'Ctrl+F6'),
              None, (' Том…', 'Alt+F1'), (' Перечитать', 'Ctrl+R')],
    'Файл': [(' Просмотр', 'F3'), (' Правка', 'F4'), (' Копировать', 'F5'), (' Перенести', 'F6'), (' Новая папка', 'F7'),
             (' В корзину', 'F8'), (' Удалить насовсем', 'Shift+F8'), None, (' Выбрать все', 'Серый +'),
             (' Снять выбор', 'Серый −'), (' Обратить выбор', 'Серый *')],
    'Команды': [(' Меню пользователя', 'F2'), (' Изменить меню пользователя', ''), None, (' Поменять панели', 'Ctrl+U'),
                (' Убрать панели', 'Ctrl+O')],
    'Настройки': [('•Скрытые файлы', 'Ctrl+H'), ('•Помнить папки панелей', '')],
}
ITEMS['Правая'] = [it if not it or it[0] != ' Том…' else (' Том…', 'Alt+F2') for it in ITEMS['Левая']]


def menu(var, which, on):
    s, C = base(var)
    pos = menubar(s, C, MENUS.index(which))
    items = ITEMS[which]
    w = max(len(t) + len(k) for t, k in (i for i in items if i)) + 6
    x = min(pos[MENUS.index(which)], s.c - w - 1)            # clamped at the right edge
    s.box(x - 1, 1, w, len(items) + 2, 0, 7, False)
    for i, it in enumerate(items):
        yy = 2 + i
        if it is None:
            s.hline(x - 1, yy, w, 0, 7, '├', '─', '┤')
            continue
        fg, bg = (15, 4) if i == on else (0, 7)
        s.put(x, yy, (it[0]).ljust(w - 2 - len(it[1]) - 1) + it[1] + ' ', fg, bg)
    return s


USER = [('h', 'Последние 20 строк', 'tail -n 20 %f'), ('m', 'Постранично', 'more %f'), ('w', 'Строки, слова, байты', 'wc %f'),
        ('l', 'Запустить в Lua', 'lua %f'), ('s', 'Выполнить как sh', 'sh %f'), ('d', 'Место на томах', 'df')]


def user(var):
    s, C = base(var)
    x, y = dialog(s, 50, len(USER) + 4, 'Меню пользователя', C)
    for i, (k, t, c) in enumerate(USER):
        fg, bg = (15, 4) if i == 0 else (0, 7)
        s.put(x + 2, y + 2 + i, (' ' + k + '  ' + t).ljust(26) + c.ljust(20), fg, bg)
    s.put(x + 2, y + len(USER) + 2, 'буква — сразу; Enter; F4 — изменить меню', 8, 7)
    return s


FILE = ['# Меню пользователя Malvina Commander (F2).',
        '# Строка с буквы в начале — пункт: буква, пробел, название.',
        '# Строки с отступом под ней — команды для sh, в папке панели.',
        '#   %f  файл под курсором     %d  папка панели',
        '#   %s  выбранные (или под курсором)   %D  папка другой панели',
        '#   %%  сам знак %; подставленное — в кавычках для sh',
        '',
        'h Последние 20 строк',
        '\ttail -n 20 %f',
        'm Постранично',
        '\tmore %f',
        'w Строки, слова, байты',
        '\twc %f',
        'l Запустить в Lua',
        '\tlua %f',
        's Выполнить как sh',
        '\tsh %f',
        'd Место на томах',
        '\tdf',
        'c Копия рядом с .bak',
        '\tcp %f %f.bak']


def file_(var):
    s, C = base(var)
    s.fill(0, 0, s.c, s.r - 1, 0)
    s.put(0, 0, ' /disk/System/Settings/mc.menu'.ljust(s.c), 0, 6)
    for i, t in enumerate(FILE):
        t = t.replace('\t', '        ')
        s.put(0, 1 + i, t, 8 if t.startswith('#') else (15 if t[:1].strip() else 7), 0, bool(t[:1].strip()) and not t.startswith('#'))
    return s


def main():
    tiles = [
        label(menu('A', 'Левая', 0).image(), 'D1 · F9 — «Левая»', 'сортировка этой панели (• — текущая), её том, перечитать'),
        label(menu('A', 'Файл', 2).image(), 'D2 · «Файл» (эскиз A3)', 'без «Открыть с помощью…» и «Свойств»: Shift+Enter и Ctrl+L заняты'),
        label(menu('A', 'Команды', 0).image(), 'D3 · «Команды»', '«Изменить меню» открывает mc.menu в edit'),
        label(menu('A', 'Настройки', 1).image(), 'D4 · «Настройки»', 'Enter переключает; всё пишется в mc.cfg при выходе'),
        label(menu('A', 'Правая', 5).image(), 'D5 · «Правая» у правого края', 'меню не вылезает за экран'),
        label(user('A').image(), 'D6 · F2 — меню пользователя (эскиз A10)', 'из mc.menu; нет файла — меню по умолчанию'),
        label(file_('A').image(), 'D7 · формат mc.menu (как у mc)', '%f %s %d %D подставляются в кавычках'),
    ]
    W = 2 * tiles[0].width + 30
    rows = (len(tiles) + 1) // 2
    H = rows * (tiles[0].height + 20) + 90
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'О9.6 · Malvina Commander — меню F9 и меню пользователя F2', font=UI, fill=(0x1E, 0x22, 0x28))
    y0 = 40
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), y0 + (i // 2) * (t.height + 20)))
    d.text((10 + tiles[0].width + 10, y0 + (rows - 1) * (tiles[0].height + 20) + 10),
           'mc.cfg (/disk/System/Settings), пишет сам mc при выходе, если что-то изменилось:\n'
           '  left = /disk/Documents      sort.left = name\n  right = /ram                 sort.right = time\n'
           '  hidden = 1                  remember = 1\n'
           'Пути из командной строки (mc A B) важнее; ушедшая папка — /disk;\nиспорченный файл не мешает: значения по умолчанию.',
           font=UIR, fill=(0x1E, 0x22, 0x28))
    sheet.save(os.path.join(HERE, 'o96-menu.png'), optimize=True)
    print('o96-menu.png', sheet.size)


if __name__ == '__main__':
    main()
