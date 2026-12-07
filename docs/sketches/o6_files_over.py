#!/usr/bin/env python3
"""О6.2 в, slice 4: the question "the name is taken" with a check box "the same for the others" (user, 2026-12-07).
Writes o6-files-over.png. Uses o6_desk.py's drawing."""
import os
import sys
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O  # noqa: E402

TK, FR, B = O.TK, O.FR, O.B


def ask_check(b, title, lines, check, on, buttons, aw=400):
    """mv_ui_alert with a check box under the text: the window 26 higher"""
    ah = 130 + 26
    cx, cy = O.dialog(b, title, aw, ah)
    FR.put(b, TK.mark('disc', (230, 160, 40), 16).resize((28, 28), Image.LANCZOS), cx + 15, cy + 15)
    TK.label(b, cx + 27, cy + 34, '!', O.WHITE, B)
    for k, t in enumerate(lines):
        TK.label(b, cx + 55, cy + 27 + 18 * k, t)
    TK.check(b, cx + 55, cy + 27 + 18 * len(lines) + 2, check, on)
    for k, t in enumerate(buttons):
        TK.button(b, cx - 1 + aw - 14 - 90 - k * 100, cy - 25 + ah - 40, 90, t, 'normal', True, default=k == 0)


def cell(kind):
    b, _ = O.files_a()
    if kind == 'a':
        ask_check(b, 'Копирование', ['В «Документы» уже есть «readme.txt».', 'Заменить его?'],
                  'Так же для остальных (ещё 3)', False, ['Заменить', 'Пропустить', 'Отмена'])
    elif kind == 'b':
        ask_check(b, 'Копирование', ['В «Документы» уже есть «readme.txt».', 'Заменить его?'],
                  'Так же для остальных (ещё 3)', True, ['Заменить', 'Пропустить', 'Отмена'])
    elif kind == 'c':
        ask_check(b, 'Копирование', ['В «Документы» уже есть «план.txt».', 'Заменить его?'],
                  'Так же для остальных совпадений', False, ['Заменить', 'Пропустить', 'Отмена'])
    else:
        O.ask(b, 'Копирование', ['В «Документы» уже есть «план.txt».', 'Заменить его?'], ['Заменить', 'Пропустить', 'Отмена'], 400)
    return b


def main():
    O.sheet('О6.2, эскиз: вопрос «имя занято» с галочкой «так же для остальных» (800×600, 1:1)',
            [('A: совпадений ещё 3 — галочка со счётом, снята', cell('a')),
             ('B: она же отмечена: «Заменить» / «Пропустить» — и для трёх остальных без вопросов', cell('b')),
             ('C: вариант без счёта: «Так же для остальных совпадений»', cell('c')),
             ('D: совпадение последнее (или одно) — галочки нет, вопрос как сейчас', cell('d'))],
            ['Галочка видна, только если впереди есть ещё совпадения (их считаем заранее, при обходе источника: копирование уже знает весь список).',
             'Отмечена + «Заменить» — дальше заменяет без вопросов, + «Пропустить» — пропускает; «Отмена» останавливает всё, как сейчас. Действует до конца этой вставки.',
             'Папки: если такая папка уже есть — не спрашиваем, копируем в неё (слияние); спрашиваем только про файлы внутри.',
             'Нужна правка ui: вопрос с галочкой (новый слот, ответ — номер кнопки и состояние галочки).'],
            'o6-files-over.png')


if __name__ == '__main__':
    main()
