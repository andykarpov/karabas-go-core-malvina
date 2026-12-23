#!/usr/bin/env python3
"""О50 sketch for approval: the button «Проверить» on the Catalogue's window, in the row of the tabs, in the approved look of o24_store.py:
    python3 docs/sketches/o50_check.py  ->  docs/sketches/o50-check.png"""
import o24_store as ST

OD, FR, TK = ST.OD, ST.FR, ST.TK
R, B, TXT, DIM, WHITE = ST.R, ST.B, ST.TXT, ST.DIM, ST.WHITE
BW, BH = 110, 24
ROOM = 'на SD2 свободно 5,3 ГБ'
#    language, tabs, the button, "Updates: ...", "Update all", "Check once a day"
LANGS = [('RU', 'Каталог программ', ('Каталог', 'Обновления (12)', 'Установлено'), 'Проверить'),
         ('UK', 'Каталог програм', ('Каталог', 'Оновлення (12)', 'Встановлено'), 'Перевірити'),
         ('OL', 'Каталог праграм', ('Каталог', 'Абнавления (12)', 'Установлено'), 'Праверить'),
         ('ZM', 'Каталог програм (базар)', ('Каталог', 'Обновлєнія (12)', 'Поставлено'), 'Провірить'),
         ('EN', 'Catalogue of programs', ('Catalogue', 'Updates (12)', 'Installed'), 'Check')]


def check(b, x, y, w, st='normal', text='Проверить'):
    """over the tabs' line, at the right edge; x, y: the page's corner (46 under the window's)"""
    if FR.width(R, 13, text) > BW - 16:
        raise SystemExit('o50: does not fit: ' + text)
    TK.button(b, x + w - 10 - BW, y - 46 + 6, BW, text, st, False)


def cell(page, st='normal', status=None):
    keep = OD.status                    # the cell of o24 with its line at the bottom said anew
    if status:
        OD.status = lambda b, x, y, w, s, *a: keep(b, x, y, w, status, *a)
    b = (ST.cell_a, ST.cell_b, ST.cell_d)[page]()
    OD.status = keep
    check(b, ST.WX + 1, ST.WY + 25 + 46, ST.WW - 2, st)
    return b


def langs():
    b = OD.desk('Каталог программ', ST.MENUS, sd2=False)
    for k, (l, name, tabs, t) in enumerate(LANGS):
        cx, cy, cw, ch = OD.win(b, ST.WX, 34 + 108 * k, ST.WW, 92, name, True)
        TK.tabs(b, cx + 10, cy + 10, list(tabs), 0, False, w=cw - 20)
        check(b, cx, cy + 46, cw, text=t)
    OD.topbar(b, 'Каталог программ', ST.MENUS)
    return b


def main():
    OD.sheet('О50: «Каталог», кнопка «Проверить» в ряду вкладок (800×600, 1:1)',
             [('A: «Каталог»', cell(0, status='Программ в каталоге: 34 · проверен вчера в 17:40 · ' + ROOM)),
              ('B: «Обновления»', cell(1)),
              ('C: «Установлено»', cell(2)),
              ('D: идёт проверка — кнопка неактивна, внизу «Каталог запрашивается…»', cell(0, 'disabled', 'Каталог запрашивается…')),
              ('E: ряд вкладок на всех языках, счётчик двузначный', langs())],
             ['Кнопка на всех трёх вкладках на одном месте; делает то же, что «Файл → Проверить сейчас» (Ctrl+R).',
              'Итог — как сейчас: время проверки внизу, при ошибке — окно с причиной.',
              'Во время установки кнопка тоже неактивна, как и пункт меню.'],
             'o50-check.png')


if __name__ == '__main__':
    main()
