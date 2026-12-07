#!/usr/bin/env python3
"""О6.2: the context menus of Files and «Открыть с помощью» (user, 2026-12-07). Writes o6-files-ctx.png.
Uses o6_desk.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O  # noqa: E402

TK, FR, DS, CU = O.TK, O.FR, O.DS, O.CU


def base(sel, path='/disk', rows=None, title=None, status=None, side=0):
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = O.win(b, 24, 40, 700, 476, title or 'Файлы — ' + path)
    O.sidebar(b, cx, cy, ch - 22, sel=side, sd2=False)
    O.toolbar(b, cx + 150, cy + 8, cw - 160, path)
    O.table(b, cx + 150, cy + 40, cw - 160, ch - 72, O.FILES if rows is None else rows, sel=sel, empty=rows == [])
    O.status(b, cx, cy + ch - 22, cw, status or '19 объектов, выделен 1 (4 КБ) · свободно 9,8 МБ из 16 МБ')
    O.topbar(b, 'Файлы', O.FM_MENUS)
    return b, (cx, cy, cw, ch)


def row_y(cy, k):
    return cy + 40 + 23 + 20 * k


def file_menu():
    """a text file: Открыть (its default: Блокнот), Открыть с помощью ▸ (the programs that open .txt)"""
    b, (cx, cy, cw, ch) = base(12)
    y = row_y(cy, 12) + 10
    items = [('Открыть', 'Enter', 'normal'), ('Открыть с помощью', '>', 'hover'), None,
             ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'normal'), None,
             ('Переименовать', 'F2', 'normal'), ('В корзину', 'Del', 'normal'), None, ('Свойства', '', 'disabled')]
    O.menu(b, 330, y, items, w=220)
    sub = [('Блокнот', 'по умолч.', 'normal', O.prog_icon('docs', 16)), ('Терминал (cat)', '', 'hover', O.prog_icon('term', 16)),
           None, ('Выбрать по умолчанию…', '', 'normal')]
    O.menu(b, 330 + 220 - 4, y + 24, sub, w=230)
    CU.show(b, O.ARROW, 330 + 220 + 60, y + 24 + 4 + 24 + 12)
    return b


def dir_menu():
    b, (cx, cy, cw, ch) = base(3, status='19 объектов, выделена папка · свободно 9,8 МБ из 16 МБ')
    y = row_y(cy, 3) + 10
    items = [('Открыть', 'Enter', 'normal'), ('Открыть в новом окне', '', 'hover'), None,
             ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'normal'), ('Вставить в папку', '', 'normal'), None,
             ('Переименовать', 'F2', 'normal'), ('В корзину', 'Del', 'normal')]
    O.menu(b, 260, y, items, w=230)
    CU.show(b, O.ARROW, 320, y + 4 + 24 + 12)
    return b


def empty_menu():
    b, (cx, cy, cw, ch) = base(-1, status='19 объектов · свободно 9,8 МБ из 16 МБ')
    y = cy + 40 + 23 + 20 * 18 + 6
    items = [('Новая папка', 'Ctrl+Shift+N', 'hover'), ('Вставить', 'Ctrl+V', 'normal'), None,
             ('Списком', 'Ctrl+1', 'checked'), ('Значками', 'Ctrl+2', 'normal'), None, ('Скрытые файлы', 'Ctrl+H', 'normal')]
    h = O.menu(b, 420, y - 150, items, w=240)
    CU.show(b, O.ARROW, 470, y - 150 + 4 + 12)
    return b


def trash_menu():
    rows = [('txt', 'notes.txt', '2 КБ', '03.12.2026 01:13'), ('dir', 'Box', '', '07.12.2026 01:46'), ('txt', 'z.txt', '1 Б', '02.12.2026 02:25')]
    rows = [rows[1], rows[0], rows[2]]
    b, (cx, cy, cw, ch) = base(1, '/disk/.Trash', rows, status='3 объекта, выделен 1 (2 КБ) · свободно 9,8 МБ из 16 МБ', side=7)
    y = row_y(cy, 1) + 10
    items = [('Восстановить', '', 'hover'), None, ('Копировать', 'Ctrl+C', 'normal'), None,
             ('Удалить навсегда', 'Del', 'normal'), None, ('Очистить корзину', '', 'normal')]
    O.menu(b, 300, y, items, w=220)
    CU.show(b, O.ARROW, 350, y + 4 + 12)
    return b


def main():
    O.sheet('О6.2, эскиз: контекстные меню «Файлов» и «Открыть с помощью» (800×600, 1:1)',
            [('A: правая кнопка на файле: «Открыть с помощью ▸» — программы, что умеют .txt', file_menu()),
             ('B: на папке', dir_menu()),
             ('C: на пустом месте списка', empty_menu()),
             ('D: в корзине', trash_menu())],
            ['Правая кнопка (и клавиша Menu, Shift+F10) выделяет строку под курсором и открывает меню у курсора; пункты те же, что в меню окна, с клавишами.',
             '«Открыть» (Enter, двойной щелчок) — программой по умолчанию для типа; «Открыть с помощью ▸» — все программы, что заявили этот тип, и «Выбрать по умолчанию…».',
             'Кто что умеет: программа пишет свои типы в заголовке MVX2 (как значок и имя): Блокнот — txt, md, lua, sh, cfg…; Терминал — «показать текст (cat)», «запустить .lua / .sh».',
             'По умолчанию: выбор пользователя в /disk/System/Settings/open.cfg («txt = /disk/Programs/Notepad.mvx»), без выбора — первая программа, что заявила тип.',
             'Пока Блокнота нет: .txt — Терминал (cat), .lua / .sh — Терминал (запуск), как сейчас. Программа уже открыта — файл уходит ей (mv_app_open, правка 61 о).'],
            'o6-files-ctx.png')


if __name__ == '__main__':
    main()
