#!/usr/bin/env python3
"""О68 (proposed): «Почта» — an IMAP mailbox: the folders, the letters, the letter under them; the account; a letter with files; an answer.
Writes o68-mail.png. The names and letters are invented."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O   # noqa: E402

TK, FR, R, B = O.TK, O.FR, O.R, O.B
TXT, WHITE, OFF, ACC, LINE = O.TXT, O.WHITE, O.OFF, O.ACC, O.LINE
DIM = (96, 104, 116)
NAME, MENUS = 'Почта', ('Файл', 'Правка', 'Письмо', 'Вид', 'Справка')
FOLDERS = [('Входящие', 3), ('Отправленные', 0), ('Черновики', 0), ('Спам', 12), ('Корзина', 0), ('Архив', 0), ('Ретро', 0)]
MAIL = [(1, 0, 'Мария', 'Фото с выставки', '17:52'), (1, 1, 'Клуб «Ретро»', 'Встреча в субботу: программа', '16:40'), (1, 0, 'Форум zx-pk', 'Новый ответ в теме «Своя ОС»', '14:05'),
        (0, 0, 'Мария', 'Re: Во сколько поезд?', '11:20'), (0, 1, 'Мастерская', 'Счёт № 118', 'вчера'), (0, 0, 'Библиотека', 'Срок книги подходит к концу', '25.12'),
        (0, 0, 'Павел', 'Схема блока питания', '24.12')]
GREEN, AMBER = (40, 130, 80), (180, 120, 20)


def clip(font, px, s, w):
    while s and FR.width(font, px, s) > w:
        s = s[:-2].rstrip() + '…' if s.endswith('…') else s[:-1] + '…'
    return s


def base(sel, state, focus=True, dot=GREEN, folder=0, empty=False):
    b = O.desk(prog=NAME, menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 20, 40, 760, 500, NAME if empty else 'Почта — ' + FOLDERS[folder][0], focus)
    TK.rect(b, cx, cy, 150, ch - 24, O.SIDE)
    TK.rect(b, cx + 149, cy, 1, ch - 24, (210, 214, 220))
    TK.button(b, cx + 10, cy + 8, 129, 'Написать', 'disabled' if empty else 'normal', True)
    FR.text(b, B, 11, cx + 10, cy + 54, '' if empty else 'malina@example.org', (110, 116, 126))
    for k, (n, new) in enumerate([] if empty else FOLDERS):
        yy = cy + 62 + 24 * k
        on = k == folder
        if on:
            TK.rect(b, cx + 4, yy, 141, 23, ACC)
        TK.label(b, cx + 12, yy + 16, n, WHITE if on else TXT, B if new else R)
        if new:
            s = str(new)
            FR.text(b, B, 12, cx + 138 - FR.width(B, 12, s), yy + 16, s, WHITE if on else DIM)
    x, w = cx + 150, cw - 150
    TK.rect(b, x, cy, w, 164, WHITE)
    for k, (new, clipd, who, what, when) in enumerate([] if empty else MAIL):
        yy = cy + 23 * k + 1
        on = k == sel
        if on:
            TK.rect(b, x, yy, w - 15, 23, ACC if focus else (212, 218, 228))
        c = WHITE if on and focus else TXT
        f = B if new else R
        if new:
            TK.rect(b, x + 7, yy + 8, 6, 6, WHITE if on and focus else ACC)
        TK.label(b, x + 20, yy + 16, clip(f, 13, who, 126), c, f)
        TK.label(b, x + 154, yy + 16, clip(f, 13, what, 330), c, f)
        if clipd:
            FR.text(b, R, 11, x + 498, yy + 16, 'файл', (210, 220, 236) if on and focus else DIM)
        FR.text(b, R, 12, x + w - 24 - FR.width(R, 12, when), yy + 16, when, (210, 220, 236) if on and focus else DIM)
    if not empty:
        TK.scrollbar(b, x + w - 15, cy, 164, 0, 28, True)
    TK.rect(b, x, cy + 164, w, 1, LINE)
    TK.rect(b, cx, cy + ch - 24, cw, 1, (214, 218, 224))
    TK.rect(b, cx + 12, cy + ch - 15, 7, 7, dot)
    FR.text(b, R, 12, cx + 26, cy + ch - 7, state, DIM)
    return b, (cx, cy, cw, ch), (x, w)


def letter(b, box, area, who, when, subj, lines, files=()):
    (cx, cy, cw, ch), (x, w) = box, area
    top, end = cy + 165, cy + ch - 24
    TK.rect(b, x, top, w, end - top, WHITE)
    TK.label(b, x + 14, top + 22, subj, TXT, B)
    FR.text(b, R, 12, x + 14, top + 41, who, DIM)
    FR.text(b, R, 12, x + w - 26 - FR.width(R, 12, when), top + 41, when, DIM)
    TK.rect(b, x + 14, top + 50, w - 42, 1, (224, 227, 232))
    y = top + 70
    for s in lines:
        q = s.startswith('>')
        TK.label(b, x + 14, y, s, (70, 100, 140) if q else TXT)
        y += 18
    if files:
        fy = end - 12 - 30 * len(files)
        TK.rect(b, x + 14, fy, w - 42, 1, (224, 227, 232))
        for k, (kind, n, size) in enumerate(files):
            FR.put(b, O.file_icon(kind), x + 16, fy + 9 + 30 * k)
            TK.label(b, x + 38, fy + 22 + 30 * k, n, TXT)
            FR.text(b, R, 12, x + 60 + FR.width(R, 13, n), fy + 22 + 30 * k, size, DIM)
            TK.button(b, x + w - 28 - 210, fy + 4 + 30 * k, 100, 'Открыть', 'normal' if kind == 'img' else 'disabled', True)
            TK.button(b, x + w - 28 - 100, fy + 4 + 30 * k, 100, 'На SD2', 'normal', True)


def cell_a():
    b, box, area = base(3, 'Входящие: 214 писем, новых 3 · проверено в 17:58')
    letter(b, box, area, 'Мария <maria@example.org>', '27 декабря 2026, 11:20', 'Re: Во сколько поезд?',
           ['Привет!', '', 'Поезд в 9:40, встречаемся у главного входа.', 'Возьми, пожалуйста, книгу и зарядку.', '', '> Напомни, во сколько мы выезжаем', '> и откуда?'])
    O.topbar(b, NAME, MENUS)
    return b


def cell_b():
    b, box, area = base(1, 'Файл «Программа.pdf»: 41 КБ из 118 · 5 КБ/с', dot=AMBER)
    letter(b, box, area, 'Клуб «Ретро» <club@example.org>', '27 декабря 2026, 16:40', 'Встреча в субботу: программа',
           ['Здравствуйте!', '', 'Ждём всех в субботу в 12:00. Программа и схема проезда — в файлах.'],
           [('img', 'Проезд.png', '64 КБ'), ('file', 'Программа.pdf', '118 КБ')])
    O.topbar(b, NAME, MENUS)
    return b


def cell_c():
    b, box, area = base(None, 'Ящик ещё не задан', focus=False, dot=AMBER, empty=True)
    aw, ah = 460, 290
    ax, ay = O.dialog(b, 'Почтовый ящик', aw, ah)
    TK.label(b, ax + 16, ay + 30, 'Служба:')
    O.drop(b, ax + 156, ay + 13, aw - 174, 'Яндекс Почта')
    for k, (lab, v, st) in enumerate((('Адрес:', 'malina@example.org', 'normal'), ('Пароль приложения:', '••••••••••••', 'focus'))):
        TK.label(b, ax + 16, ay + 66 + 36 * k, lab)
        TK.field(b, ax + 156, ay + 49 + 36 * k, aw - 174, v, st)
    TK.check(b, ax + 156, ay + 122, 'Запомнить пароль', True)
    FR.text(b, R, 12, ax + 16, ay + 166, 'Нужен не обычный пароль, а «пароль приложения»: его создают', DIM)
    FR.text(b, R, 12, ax + 16, ay + 184, 'на сайте почты. Запомненный лежит на карте открытым текстом.', DIM)
    TK.button(b, ax - 1 + aw - 14 - 110, ay - 25 + ah - 40, 110, 'Войти', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 110 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, NAME, MENUS)
    return b


def cell_d():
    b, box, area = base(3, 'Входящие: 214 писем, новых 3 · проверено в 17:58', focus=False)
    cx, cy, cw, ch = O.win(b, 110, 96, 600, 420, 'Re: Во сколько поезд?', True)
    TK.rect(b, cx, cy, cw, ch, (246, 246, 247))
    for k, (lab, v) in enumerate((('Кому:', 'maria@example.org'), ('Тема:', 'Re: Во сколько поезд?'))):
        TK.label(b, cx + 14, cy + 28 + 32 * k, lab)
        TK.field(b, cx + 70, cy + 11 + 32 * k, cw - 84, v, 'normal')
    TK.rect(b, cx + 14, cy + 78, cw - 28, ch - 78 - 52, LINE)
    TK.rect(b, cx + 15, cy + 79, cw - 30, ch - 80 - 52, WHITE)
    for k, s in enumerate(('Книгу взял, буду у входа в 9:20.', '', 'Мария, 27 декабря, 11:20:', '> Поезд в 9:40, встречаемся у главного входа.', '> Возьми, пожалуйста, книгу и зарядку.')):
        TK.label(b, cx + 24, cy + 100 + 18 * k, s, (70, 100, 140) if s.startswith('>') else TXT)
    TK.button(b, cx + 14, cy + ch - 40, 130, 'Вложить файл…', 'normal', True)
    TK.button(b, cx + cw - 14 - 110, cy + ch - 40, 110, 'Отправить', 'normal', True, default=True)
    O.topbar(b, NAME, MENUS)
    return b


def cell_e():
    b, box, area = base(3, 'Входящие: 214 писем, новых 3 · проверено в 17:58')
    letter(b, box, area, 'Мария <maria@example.org>', '27 декабря 2026, 11:20', 'Re: Во сколько поезд?', ['Привет!', '', 'Поезд в 9:40, встречаемся у главного входа.'])
    mx = O.topbar(b, NAME, MENUS, open_menu='Письмо')
    O.menu(b, mx, 24, [('Проверить почту', 'F5', 'normal'), None, ('Ответить', 'Ctrl+R', 'normal'), ('Переслать', '', 'normal'), None,
                       ('Пометить непрочитанным', 'Ctrl+U', 'hover'), ('Сохранить текст на SD2…', 'Ctrl+S', 'normal'), None, ('В корзину', 'Del', 'normal')], w=270)
    return b


def cell_f():
    b, box, area = base(None, 'Ящик ещё не задан', focus=False, dot=AMBER, empty=True)
    aw, ah = 460, 330
    ax, ay = O.dialog(b, 'Почтовый ящик', aw, ah)
    TK.label(b, ax + 16, ay + 30, 'Служба:')
    O.drop(b, ax + 156, ay + 13, aw - 174, 'Другая')
    for k, (lab, v, st) in enumerate((('Адрес:', 'malina@example.org', 'normal'), ('Сервер IMAP:', 'mail.example.org', 'focus'), ('Имя для входа:', 'malina', 'normal'), ('Пароль:', '••••••••••••', 'normal'))):
        TK.label(b, ax + 16, ay + 66 + 36 * k, lab)
        TK.field(b, ax + 156, ay + 49 + 36 * k, aw - 174 - (80 if k == 1 else 0), v, st)
    TK.field(b, ax + aw - 18 - 70, ay + 85, 70, '993', 'normal')
    TK.check(b, ax + 156, ay + 194, 'Запомнить пароль', True)
    FR.text(b, R, 12, ax + 16, ay + 238, 'Только с шифрованием (TLS). Запомненный пароль — открытым текстом.', DIM)
    TK.button(b, ax - 1 + aw - 14 - 110, ay - 25 + ah - 40, 110, 'Войти', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 110 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, NAME, MENUS)
    return b


def icon(n=48):
    """an envelope, its flap open a little, a red seal (drawn at 8x, reduced)"""
    from PIL import Image, ImageDraw
    s = 8
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    q = lambda *a: tuple(v * s for v in a)
    d.rounded_rectangle(q(3, 10, 45, 40), 3 * s, fill=(250, 246, 234), outline=(96, 104, 120), width=s + s // 2)
    d.line(q(4.5, 38.5, 19, 25), fill=(170, 172, 176), width=s)
    d.line(q(43.5, 38.5, 29, 25), fill=(170, 172, 176), width=s)
    d.polygon(q(4, 11.5, 44, 11.5, 24, 29), fill=(226, 234, 246), outline=(96, 104, 120), width=s + s // 2)
    d.ellipse(q(18.5, 21, 29.5, 32), fill=(204, 58, 50), outline=(150, 34, 30), width=s)
    d.line(q(21.5, 26.5, 23.5, 28.7), fill=(255, 255, 255), width=s + s // 2)
    d.line(q(23.5, 28.7, 26.8, 24.4), fill=(255, 255, 255), width=s + s // 2)
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    import sys
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    O.sheet('О68, эскиз: «Почта» — свой ящик по IMAP (800×600, 1:1)',
            [('A: папки, письма, выбранное письмо под ними; новые — жирным', cell_a()),
             ('B: письмо с файлами: они качаются только по нажатию', cell_b()),
             ('C: ящик: служба из списка, её сервер программа знает', cell_c()),
             ('D: ответ', cell_d()),
             ('E: действия с письмом', cell_e()),
             ('F: своя почта: сервер вручную', cell_f())],
            ['Письма остаются на сервере. Качается список заголовков и текст выбранного письма, картинки и файлы — только по кнопке.',
             'Вход небыстрый: на плате с другими сайтами было 8–20 секунд, с почтовыми не измерено. Дальше соединение держится.',
             'Нужен ESP8266: через один ZiFi32 почта невозможна.'],
            'o68-mail.png')
