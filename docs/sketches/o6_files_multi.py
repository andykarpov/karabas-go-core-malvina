#!/usr/bin/env python3
"""О6.2, OS-API 61 с (proposed): several rows selected in Files — Ctrl / Shift (user, 2026-12-07). Writes
o6-files-multi.png. Uses o6_desk.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O  # noqa: E402

TK, FR, DS, CU, DO = O.TK, O.FR, O.DS, O.CU, O.DO

SEL = {6, 11, 12, 13, 14}
ST5 = '19 объектов, выделено 5 (593 КБ) · свободно 9,8 МБ из 16 МБ'


def base(sel, cursor, status, focus=True, path='/disk', title=None, side=0):
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = O.win(b, 24, 40, 700, 476, title or 'Файлы — ' + path, focus=focus)
    O.sidebar(b, cx, cy, ch - 22, sel=side, sd2=False)
    O.toolbar(b, cx + 150, cy + 8, cw - 160, path)
    O.table(b, cx + 150, cy + 40, cw - 160, ch - 72, O.FILES, sel=sel, cursor=cursor, focus=focus)
    O.status(b, cx, cy + ch - 22, cw, status)
    O.topbar(b, 'Файлы', O.FM_MENUS)
    return b, (cx, cy, cw, ch)


def row_y(cy, k):
    return cy + 40 + 23 + 20 * k


def table_a():
    """Ctrl+click on «отчёт…», click on «картинка.png», Shift+click on «обои.png»"""
    b, (cx, cy, cw, ch) = base(SEL, 14, ST5)
    CU.show(b, O.ARROW, 300, row_y(cy, 14) + 8)
    return b


def grid_b():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = O.win(b, 24, 40, 700, 476, 'Файлы — /disk')
    O.sidebar(b, cx, cy, ch - 22)
    O.toolbar(b, cx + 150, cy + 8, cw - 160, '/disk')
    gx, gy, gw, gh = cx + 150, cy + 40, cw - 160, ch - 72
    TK.rect(b, gx, gy, gw, gh, O.WHITE)
    TK.frame(b, gx, gy, gw, gh, O.LINE, cut=False)
    cols = (gw - 15) // 88
    sel, cur = {6, 7, 8, 9}, 9
    for k, (kind, n, size, date) in enumerate(O.FILES):
        x, y = gx + 6 + (k % cols) * 88, gy + 6 + (k // cols) * 76
        if y + 72 > gy + gh:
            break
        if k in sel:
            TK.rect(b, x + 2, y, 84, 72, (206, 218, 238))
            TK.frame(b, x + 2, y, 84, 72, O.ACC_L)
        if k == cur:
            O.dots(b, x + 4, y + 2, 80, 68, O.ACC)
        ic = O.file_icon(kind, 32) if kind != 'dir' else DS.to4444(DO.app('files', 32))
        DS.put(b, ic, x + 28, y + 6)
        nm = O.clip(n, O.R, 12, 80)
        tw = FR.width(O.R, 12, nm)
        FR.text(b, O.R, 12, x + 44 - tw // 2, y + 56, nm, O.TXT)
    TK.scrollbar(b, gx + gw - 15, gy + 1, gh - 2, 2, 260, True)
    O.status(b, cx, cy + ch - 22, cw, '19 объектов, выделено 4 (23 КБ) · свободно 9,8 МБ из 16 МБ')
    O.topbar(b, 'Файлы', O.FM_MENUS)
    return b


def menu_c():
    """the right button on a selected row: the set stays; the items for one only are grey"""
    b, (cx, cy, cw, ch) = base(SEL, 12, ST5)
    y = row_y(cy, 12) + 10
    items = [('Открыть', 'Enter', 'disabled'), ('Открыть с помощью', '>', 'disabled'), None,
             ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'hover'), None,
             ('Переименовать', 'F2', 'disabled'), ('В корзину (5)', 'Del', 'normal'), None, ('Свойства', '', 'disabled')]
    O.menu(b, 330, y, items, w=220)
    CU.show(b, O.ARROW, 380, y + 4 + 24 * 2 + 8 + 24 + 12)
    return b


def ram_d():
    """RAM: no trash — the question for the whole set; the window under it without the focus: the set grey"""
    b, (cx, cy, cw, ch) = base(SEL, 14, ST5.replace('9,8 МБ из 16 МБ', '3,4 МБ из 4,0 МБ'), focus=False, path='/ram', side=2)
    O.ask(b, 'Удаление', ['Удалить навсегда 5 объектов', '(593 КБ)? На RAM-диске нет корзины.'], ['Удалить', 'Отмена'], aw=380)
    return b


def main():
    O.sheet('О6.2, эскиз: выделение нескольких файлов — Ctrl и Shift (800×600, 1:1)',
            [('A: Ctrl+щелчок — добавить / убрать, Shift+щелчок — диапазон; пунктир — курсор', table_a()),
             ('B: значками — так же; Shift+стрелки — по порядку, не прямоугольником', grid_b()),
             ('C: правая кнопка на выделенной строке — меню для всех пяти', menu_c()),
             ('D: на RAM — один вопрос на всех; окно без фокуса — выделение серое', ram_d())],
            ['Щелчок — одна строка; Ctrl+щелчок — добавить / убрать строку; Shift+щелчок, Shift+стрелки / Home / End / PgUp / PgDn — диапазон от якоря; Ctrl+A — всё.',
             'Ctrl+стрелки — двигают курсор (пунктир), не трогая выделения; Ctrl+Пробел — добавить / убрать строку под курсором. Стрелка без Ctrl / Shift — снова одна строка.',
             'Правая кнопка: на выделенной строке — выделение остаётся, меню для всех; на невыделенной — выделяется только она; на пустом месте — снимается.',
             'Для нескольких: Открыть, Открыть с помощью, Переименовать — серые; Копировать / Вырезать / В корзину / Восстановить / Удалить навсегда — для всех, одним окном «Копирование: 2 из 5».',
             'Имя уже есть: «Заменить / Пропустить / Отмена» + галочка «Для всех» (alert_check, правка н). Строка состояния: «выделено N (размер)», у папок без размера.'],
            'o6-files-multi.png')


if __name__ == '__main__':
    main()
