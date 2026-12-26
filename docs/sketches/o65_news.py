#!/usr/bin/env python3
"""О65 (proposed): «Новости», a reader of the FujiNews server (FujiNet). Writes o65-news.png.
Every headline and text here is made up; the server's own are English only, in plain ASCII."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import n16_irc as I   # noqa: E402

O, TK, FR = I.O, I.TK, I.FR
R, B, TXT, ACC, WHITE, OFF, DIM = I.R, I.B, I.TXT, I.ACC, I.WHITE, I.OFF, I.DIM
MENUS = ('Файл', 'Правка', 'Вид', 'Справка')
TOPICS = ['Главное', 'В мире', 'Бизнес', 'Наука', 'Техника', 'Здоровье', 'Культура', 'Политика', 'Спорт']
SIDE = 130
NEWS = [('26 дек', '18:40', 'Village clock runs backwards for a week, nobody complains', 0),
        ('26 дек', '15:12', 'Researchers teach an old plotter to draw snowflakes, and it refuses to draw the same one twice even when asked politely', 0),
        ('26 дек', '09:05', 'Lighthouse museum opens its doors after a long repair', 1),
        ('25 дек', '21:30', 'A robot librarian returns a book that was borrowed in 1974', 0),
        ('25 дек', '14:22', 'Why the smallest railway in the valley keeps its paper tickets', 1),
        ('24 дек', '19:48', 'Amateur astronomers count shooting stars from a rooftop garden and publish the full table for everybody to check', 0),
        ('24 дек', '08:10', 'Bakery prints its recipes on punched cards', 0),
        ('23 дек', '16:55', 'Floppy disks found in an attic turn out to hold a complete map of the town as it was forty years ago', 1),
        ('23 дек', '11:03', 'Tide tables go online, sailors keep the almanac', 0),
        ('22 дек', '20:17', 'School computer club builds a weather station from spare parts', 0)]
ART = ['The clock on the market square has been running backwards since Monday, and the people of the village have decided to leave it alone.',
       '"It is right twice a day, as before," says the keeper, who has looked after the mechanism for thirty years. "Only the order is different."',
       'WHAT HAPPENED',
       'A worn gear was put in the wrong way round during the winter cleaning. The spare one is on its way, but the snow has closed the mountain road.',
       'Until then the bakery opens by the church bell, the bus leaves when it is full, and visitors come to take pictures.',
       '• the repair is planned for January;', '• the bell is not affected;', '• a second clock, at the station, shows the usual time.',
       'The council will vote next week on whether the clock should stay as it is. Early talks at the inn suggest a close result.']


def wrap(t, w, font=R, px=13, most=99):
    out, cur = [], ''
    for word in t.split():
        s = (cur + ' ' + word).strip()
        if FR.width(font, px, s) > w and cur:
            out.append(cur)
            cur = word
        else:
            cur = s
    out.append(cur)
    if len(out) > most:
        s = out[most - 1]
        while FR.width(font, px, s + '…') > w:
            s = s[:-1]
        out = out[:most - 1] + [s + '…']
    return out


def base(title, sel, state, info=''):
    b = O.desk(prog='Новости', menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    cx, cy, cw, ch = O.win(b, 60, 40, 680, 490, title, True)
    foot = 24
    TK.rect(b, cx, cy, SIDE, ch - foot, O.SIDE)
    TK.rect(b, cx + SIDE - 1, cy, 1, ch - foot, (210, 214, 220))
    for k, t in enumerate(TOPICS):
        yy = cy + 8 + k * 24
        if k == sel:
            TK.rect(b, cx + 4, yy, SIDE - 9, 22, ACC)
        FR.text(b, B if k == sel else R, 13, cx + 14, yy + 16, t, WHITE if k == sel else TXT)
    TK.rect(b, cx + SIDE, cy, cw - SIDE, ch - foot, WHITE)
    TK.rect(b, cx, cy + ch - foot, cw, 1, (200, 204, 212))
    FR.text(b, R, 11, cx + 8, cy + ch - 8, state, DIM)
    FR.text(b, R, 11, cx + cw - 8 - FR.width(R, 11, info), cy + ch - 8, info, DIM)
    return b, cx + SIDE, cy, cw - SIDE, ch - foot


def rows(b, x, y, w, h, sel=0):
    for k, (d, t, head, seen) in enumerate(NEWS):
        yy = y + k * 44
        if yy + 44 > y + h + 2:
            break
        on = k == sel
        if on:
            TK.rect(b, x, yy, w - 14, 44, ACC)
        c = WHITE if on else OFF if seen else TXT
        FR.text(b, R, 11, x + 10, yy + 17, d, WHITE if on else DIM)
        FR.text(b, R, 11, x + 10, yy + 33, t, WHITE if on else DIM)
        f = R if seen else B
        ls = wrap(head, w - 14 - 72, f, 13, 2)
        for j, s in enumerate(ls):
            FR.text(b, f, 13, x + 62, yy + (27 if len(ls) == 1 else 18 + 17 * j), s, c)
        TK.rect(b, x, yy + 43, w - 14, 1, (232, 235, 240))
    TK.scrollbar(b, x + w - 14, y, h, 0, 150, True)


def cell_list():
    b, x, y, w, h = base('Новости — Главное', 0, 'Обновлено в 18:52', 'Enter — читать    F5 — обновить')
    rows(b, x, y, w, h)
    O.topbar(b, 'Новости', MENUS)
    return b


def cell_article():
    b, x, y, w, h = base('Новости — Главное', 0, 'example.org · 26 декабря, 18:40', '1 из 24    Esc — к списку    ← → — соседние')
    TK.button(b, x + 12, y + 10, 92, '‹ К списку', 'normal', True)
    TK.button(b, x + w - 26 - 34, y + 10, 34, '›', 'normal', True)
    TK.button(b, x + w - 26 - 34 - 40, y + 10, 34, '‹', 'disabled', True)
    TK.rect(b, x, y + 46, w - 14, 1, (232, 235, 240))
    yy = y + 72
    for s in wrap(NEWS[0][2], w - 44, B, 18):
        FR.text(b, B, 18, x + 14, yy, s, TXT)
        yy += 24
    FR.text(b, R, 11, x + 14, yy - 3, 'example.org · 26 декабря 2026, 18:40', DIM)
    yy += 24
    for p in ART:
        head, dot = p.isupper(), p.startswith('•')
        for s in wrap(p, w - 44 - 14 * dot, B if head else R):
            if yy > y + h - 6:
                break
            FR.text(b, B if head else R, 13, x + 14 + 14 * dot, yy, s, TXT)
            yy += 18
        yy += 2 if dot else 8
    TK.scrollbar(b, x + w - 14, y + 47, h - 47, 0, 230, True)
    O.topbar(b, 'Новости', MENUS)
    return b


def cell_wait():
    b, x, y, w, h = base('Новости — Наука', 3, 'Защищённое соединение с fujinet.online…', '9 с')
    cx = x + w // 2
    t = 'Загружаю «Наука»…'
    FR.text(b, B, 15, cx - FR.width(B, 15, t) // 2, y + 160, t, TXT)
    TK.rect(b, cx - 130, y + 180, 260, 10, (228, 231, 236))
    TK.rect(b, cx - 40, y + 180, 70, 10, ACC)
    for k, s in enumerate(('Первое соединение через ESP8266 занимает до 20 секунд,', 'следующие — быстрее.')):
        FR.text(b, R, 12, cx - FR.width(R, 12, s) // 2, y + 216 + 17 * k, s, DIM)
    TK.button(b, cx - 50, y + 254, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'Новости', MENUS)
    return b


def cell_error():
    b, x, y, w, h = base('Новости — Главное', 0, 'Нет связи. Показан список от 26 декабря, 18:52', 'F5 — ещё раз')
    TK.rect(b, x, y, w, 40, (253, 243, 222))
    TK.rect(b, x, y + 39, w, 1, (230, 200, 140))
    FR.text(b, R, 13, x + 12, y + 25, 'Сервер fujinet.online не ответил.', TXT)
    TK.button(b, x + w - 126, y + 7, 112, 'Ещё раз', 'normal', True)
    rows(b, x, y + 40, w, h - 40)
    O.topbar(b, 'Новости', MENUS)
    return b


def icon(n=48):
    """a folded newspaper: a picture, a headline, columns (drawn at 8x, reduced)"""
    s = 8
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    q = lambda *a: tuple(v * s for v in a)
    d.rounded_rectangle(q(33, 13, 45, 42), 3 * s, fill=(196, 204, 216), outline=(110, 120, 138), width=s + s // 2)
    d.rounded_rectangle(q(3, 6, 38, 42), 3 * s, fill=(250, 250, 247), outline=(110, 120, 138), width=s + s // 2)
    d.rectangle(q(8, 11, 33, 17), fill=(57, 89, 140))
    d.rectangle(q(8, 21, 19, 31), fill=(224, 138, 30))
    for y in (21, 25, 29):
        d.rectangle(q(22, y, 33, y + 1.6), fill=(140, 148, 162))
    for y in (34, 38):
        d.rectangle(q(8, y, 33, y + 1.6), fill=(140, 148, 162))
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    name = 'o65-news.png'
    O.sheet('О65, эскиз: «Новости» — читалка FujiNews (800×600, 1:1); заголовки и тексты придуманы для эскиза',
            [('A. Темы слева, заголовки справа; прочитанное — серым и нежирным', cell_list()),
             ('B. Статья открывается на месте списка', cell_article()),
             ('C. Ожидание: через ESP8266 первое соединение долгое, есть «Отмена»', cell_wait()),
             ('D. Нет связи: виден прошлый список, над ним — причина', cell_error())],
            ['Новости только на английском: такими их отдаёт сервер. Подписи программы — на языке системы.',
             'Мышь: щелчок по теме — список, щелчок по заголовку — статья. Клавиши: ↑ ↓, Enter, Esc, ← →, F5, Tab — темы.',
             'Файл → Сохранить статью… (текстом), Правка → Копировать, Вид → крупный шрифт статьи.'],
            name)
    p = os.path.join(HERE, name)                        # the icon: in the sheet's upper right corner, 48 and 24
    im = Image.open(p).convert('RGB')
    for n, dx in ((48, 90), (24, 34)):
        i = icon().resize((n, n), Image.LANCZOS)
        im.paste(i, (im.width - dx, 4 + (48 - n) // 2), i)
    im.save(p)
