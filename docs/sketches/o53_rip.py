#!/usr/bin/env python3
"""О53 (proposed): «BBS» 1.2, RIPscrip 1.54. Writes o53-rip.png. The BBS shown is made up here. The strokes of the letters:
o53-fonts.json, from the Hershey fonts (its "from" says whose); "--fonts DIR" makes it anew from DIR/*.jhf."""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_cursor as CU   # noqa: E402
import o49_bbs as B      # noqa: E402

I, O, TK, FR, EGA = B.I, B.O, B.TK, B.FR, B.EGA
FONTS = {'simplex': 'futural', 'triplex': 'rowmant', 'complex': 'timesr', 'gothic': 'gothiceng', 'script': 'scripts', 'bold': 'futuram'}
USED = 'Malvina BBS Messages Files Games Chat Goodbye Triplex Gothic Script Simplex Complex Bold 0123 RIP'


def read_jhf(path):
    """ASCII 32.. in turn: (left, right, strokes)"""
    s = open(path).read().replace('\n', '')
    out, at = [], 0
    while at + 8 <= len(s):
        n = int(s[at + 5:at + 8])
        v = [(ord(s[at + 8 + 2 * k]) - 82, ord(s[at + 9 + 2 * k]) - 82) if s[at + 8 + 2 * k:at + 10 + 2 * k] != ' R' else None for k in range(n)]
        at += 8 + 2 * n
        st = [[]]
        for p in v[1:]:
            if p is None:
                st.append([])
            else:
                st[-1].append(p)
        out.append((v[0][0], v[0][1], [q for q in st if q]))
    return out


def make_fonts(d):
    f = {'from': 'The Hershey Fonts were originally created by Dr. A. V. Hershey while working at the U. S. National Bureau of Standards. '
                 'The format of the font data was originally created by James Hurt, Cognition, Inc.'}
    for k, name in FONTS.items():
        g = read_jhf(os.path.join(d, name + '.jhf'))
        f[k] = {c: g[ord(c) - 32] for c in sorted(set(USED))}
    json.dump(f, open(os.path.join(HERE, 'o53-fonts.json'), 'w'), separators=(',', ':'))


def width(f, s, k):
    return sum((f[c][1] - f[c][0]) * k for c in s)


def stroke(d, f, s, x, y, k, col, w=1, ky=None):
    """y: the middle of the letters, as the font has it"""
    ky = ky or k
    for c in s:
        l, r, st = f[c]
        for q in st:
            d.line([(round(x + (px - l) * k), round(y + py * ky)) for px, py in q], fill=col, width=w)
        x += (r - l) * k


def small(a, s, x, y, col, font='vga14'):
    for k, ch in enumerate(s):
        m = B.bits(ch, font)
        a[y:y + m.shape[0], x + 8 * k:x + 8 * k + 8][m] = EGA[col]


BTN = [(30, 226, 130, 'Messages'), (180, 226, 130, 'Files'), (330, 226, 130, 'Games'), (480, 226, 130, 'Chat'), (480, 292, 130, 'Goodbye')]


def scene(F, down=None, upto=99, text=('Click a button or press its key', '')):
    im = Image.new('RGB', (640, 350), EGA[1])
    d = ImageDraw.Draw(im)
    d.fontmode = '1'
    for y in range(0, 200):                          # a pattern fill of two colours
        for x in range((y % 2), 640, 2 + (199 - y) // 25):
            im.putpixel((x, y), EGA[9 if y < 130 else 13])
    d.ellipse((456, 62, 556, 135), fill=EGA[14], outline=EGA[15])        # RIP_CIRCLE: round on an EGA screen, flat dot for dot
    d.polygon([(0, 200), (90, 110), (150, 160), (240, 80), (350, 200)], fill=EGA[3], outline=EGA[11])
    d.polygon([(240, 80), (270, 113), (244, 124), (222, 98)], fill=EGA[15])
    d.polygon([(280, 200), (400, 130), (470, 172), (540, 140), (640, 200)], fill=EGA[2], outline=EGA[10])
    d.rectangle((0, 200, 640, 350), fill=EGA[8])
    if upto > 1:
        stroke(d, F['triplex'], 'Malvina BBS', 27, 43, 1.7, EGA[0], 2)
        stroke(d, F['triplex'], 'Malvina BBS', 24, 40, 1.7, EGA[14], 2)
    for n, (x, y, w, s) in enumerate(BTN):
        if n >= upto:
            break
        dn = n == down
        d.rectangle((x, y, x + w, y + 34), fill=EGA[7], outline=EGA[0])
        a, z = (EGA[8], EGA[15]) if dn else (EGA[15], EGA[8])
        for k in (1, 2):
            d.line((x + k, y + 34 - k, x + k, y + k, x + w - k, y + k), fill=a)
            d.line((x + k, y + 34 - k, x + w - k, y + 34 - k, x + w - k, y + k), fill=z)
        o = 1 if dn else 0
        stroke(d, F['bold'], s, x + (w - width(F['bold'], s, .72)) / 2 + o, y + 17 + o, .72, EGA[1])
    a = np.asarray(im).astype(np.int32).copy()
    if upto > 4:
        a[292:327, 30:461] = EGA[0]
        a[[292, 326], 30:461] = EGA[15]
        a[292:327, [30, 460]] = EGA[15]
        small(a, text[0], 40, 302, 10)
        small(a, text[1], 40 + 8 * len(text[0]), 302, 15)
    return a


def tall(a):
    return a[(np.arange(480) * 350) // 480]


def mouse(b, fn, x, y, hot):
    CU.show(b, CU.sprite(fn, (255, 255, 255), (0, 0, 0)), x - hot[0], y - hot[1])


def on(b, a, h=350, state='● на связи 00:01:15', info='RIP 640×350    F11 — во весь экран'):
    return B.session(b, a, 'пример', state, info, h=h)


def ask(b, title, aw, ah):
    return O.dialog(b, title, aw, ah)


def cells(F):
    a = B.desk()
    x, y = on(a, scene(F, 1))
    mouse(a, CU.hand, x + 250, y + 246, (10, 4))
    O.topbar(a, 'BBS', B.MENUS)

    t = B.desk()
    w = 640
    cx, cy, _, _ = O.win(t, 60, 28, w + 2, 25 + 480 + 27, 'BBS — пример', True, buttons=('min', 'close'))
    B.put(t, tall(scene(F)), cx, cy)
    TK.rect(t, cx, cy + 480, w, 1, (200, 204, 212))
    FR.text(t, I.R, 11, cx + 8, cy + 498, '● на связи 00:01:15', I.OK)
    s = 'RIP 4:3    F11 — во весь экран'
    FR.text(t, I.R, 11, cx + w - 8 - FR.width(I.R, 11, s), cy + 498, s, I.DIM)
    O.topbar(t, 'BBS', B.MENUS)

    e = B.desk()
    on(e, scene(F, upto=3), info='приём картинки: BUTTONS.ICN, 62 %')
    O.topbar(e, 'BBS', B.MENUS)

    m = B.desk()
    on(m, scene(F))
    mx = O.topbar(m, 'BBS', B.MENUS, open_menu='Вид')
    O.menu(m, mx, 24, [('Во весь экран', 'F11', 'normal'), None, ('Графика RIP', '', 'checked'), ('Пропорции 4:3', '', 'normal'), None,
                       ('Кодировка: CP437', '', 'checked'), ('Кодировка: CP866', '', 'normal'), ('Кодировка: KOI8-R', '', 'normal'),
                       ('Кодировка: UTF-8', '', 'normal'), None, ('Мигание', '', 'checked'),
                       ('Показать прокрученное', 'Shift+PgUp', 'disabled')], w=290)

    p = B.desk()
    on(p, scene(F, 1))
    aw, ah = 340, 236
    ax, ay = ask(p, 'BBS предлагает выбрать', aw, ah)
    FR.text(p, I.B, 13, ax + 16, ay + 26, 'File area', I.TXT)
    TK.rect(p, ax + 16, ay + 38, aw - 34, 108, I.WHITE)
    TK.frame(p, ax + 16, ay + 38, aw - 34, 108, (170, 176, 186))
    for k, s in enumerate(('New files', 'Pictures', 'Music', 'Search by name')):
        if k == 1:
            TK.rect(p, ax + 18, ay + 40 + 26 * k, aw - 38, 26, I.ACC)
        TK.label(p, ax + 28, ay + 58 + 26 * k, s, I.WHITE if k == 1 else I.TXT)
    TK.button(p, ax - 1 + aw - 14 - 100, ay - 25 + ah - 40, 100, 'Выбрать', 'normal', True, default=True)
    TK.button(p, ax - 1 + aw - 14 - 210, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(p, 'BBS', B.MENUS)

    q = B.desk()
    on(q, scene(F))
    aw, ah = 440, 206
    ax, ay = ask(q, 'BBS спрашивает', aw, ah)
    FR.text(q, I.R, 13, ax + 16, ay + 26, 'Your full name:', I.TXT)
    TK.field(q, ax + 16, ay + 38, aw - 34, 'Malvina', 'focus')
    TK.check(q, ax + 16, ay + 76, 'Запомнить ответ для этой BBS', False)
    FR.text(q, I.R, 11, ax + 16, ay + 112, 'Переменная FULL_NAME. Без вашего ответа на BBS уйдёт пустая строка.', I.DIM)
    TK.button(q, ax - 1 + aw - 14 - 110, ay - 25 + ah - 40, 110, 'Ответить', 'normal', True, default=True)
    TK.button(q, ax - 1 + aw - 14 - 240, ay - 25 + ah - 40, 120, 'Не отвечать', 'normal', True)
    O.topbar(q, 'BBS', B.MENUS)
    return [('A. Графика 640×350, точка в точку: щелчок по кнопке посылает её команду', a),
            ('B. То же в пропорциях 4:3 (640×480), как на экране EGA', t),
            ('C. BBS досылает картинки сама: окна нет, ход — в строке состояния', e),
            ('D. Меню «Вид»: графика RIP запоминается для каждой BBS', m),
            ('E. Кнопка BBS со списком: выбирают в окне Мальвины', p),
            ('F. BBS спрашивает переменную, которой нет: ответ только с вашего согласия', q)]


def strip(F):
    s = np.full((236, 2 * O.W + 10, 3), 255, np.int32)
    FR.text(s, I.R, 13, 0, 16, 'Шрифты из векторов Херши (свободные), 1:1 и вдвое крупнее. Ширина букв в программе будет как у шрифтов Borland, чтобы текст ложился на место', I.TXT)
    names = [('triplex', 'Triplex', 14), ('gothic', 'Gothic', 13), ('script', 'Script', 11), ('simplex', 'Simplex', 15), ('complex', 'Complex', 10), ('bold', 'Bold', 12)]
    im = Image.new('RGB', (2 * O.W + 10, 206), EGA[1])
    d = ImageDraw.Draw(im)
    for k, (f, n, c) in enumerate(names):
        x = 20 + 265 * k
        stroke(d, F[f], n, x, 30, 1, EGA[c])
        stroke(d, F[f], n, x, 88, 1.7, EGA[c])
        stroke(d, F[f], '0123 RIP', x, 160, 1.4, EGA[7])
    s[28:28 + 206] = np.asarray(im)[:, :s.shape[1]]
    return s


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--fonts':
        make_fonts(sys.argv[2])
        return
    F = json.load(open(os.path.join(HERE, 'o53-fonts.json')))
    O.sheet('О53, эскиз: «BBS» 1.2 — графика RIPscrip (800×600, 1:1); BBS придумана для эскиза', cells(F),
            ['A и B: на экране EGA точки были вытянуты вверх. Точка в точку буквы ровные, а круг сплюснут; в 4:3 круг круглый, но примерно каждая третья строка идёт дважды.',
             'Окно меняет высоту один раз, когда приходит первая команда RIP: было 640×400 (текст), стало 640×350. Обратно — к списку BBS или по «Вид → Графика RIP».',
             'Текст BBS идёт в текстовое окно, которое она задала (чёрное поле внизу). Клавиши работают как прежде.',
             'Файл → «Открыть картинку .rip…»: посмотреть файл с карты без связи.',
             'Справка → «О программе»: строка о RIPscrip и товарном знаке TeleGrafix — условие её лицензии.'],
            'o53-rip.png', strip(F))


if __name__ == '__main__':
    main()
