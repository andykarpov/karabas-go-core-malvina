#!/usr/bin/env python3
"""О46 (proposed): two terminals of old online services: «Плазма» (PLATO: IRATA.ONLINE, Cyber1) and «Видеотекс»
(viewdata: NXtel, Telstar, TeeFax...). Writes o46-online.png. The pages shown are made up here, not the services' own.
Fonts: o46-fonts.json (its "from" says whose)."""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import n16_irc as I   # noqa: E402

O, TK, FR = I.O, I.TK, I.FR
F = json.load(open(os.path.join(HERE, 'o46-fonts.json')))
PF = {c: bytes.fromhex(h) for c, h in F['plato'].items()}
BF = {int(k): v for k, v in F['bedstead'].items()}
PM = ('Файл', 'Правка', 'Вид', 'Клавиши', 'Справка')
VM = ('Файл', 'Правка', 'Вид', 'Страница', 'Справка')
ORANGE = (255, 122, 24)


# ---- PLATO: 512 x 512, y up
class Plato:
    def __init__(self, bg=(0, 0, 0)):
        self.im = Image.new('RGB', (512, 512), bg)
        self.d = ImageDraw.Draw(self.im)

    def text(self, x, y, s, col, big=1):
        for ch in s:
            g = PF.get(ch, PF[' '])
            for r in range(16):
                for c in range(8):
                    if g[r] >> (7 - c) & 1:
                        X, Y = x + c * big, 511 - y - (15 - r) * big - (big - 1)
                        self.d.rectangle((X, Y, X + big - 1, Y + big - 1), fill=col)
            x += 8 * big

    def line(self, pts, col):
        self.d.line([(x, 511 - y) for x, y in pts], fill=col)

    def arr(self):
        return np.asarray(self.im).astype(np.int32)


def lesson(mono=False):
    c = (lambda *a: ORANGE) if mono else (lambda *a: a)
    p = Plato()
    p.text(24, 480, 'MALVINA TEST LESSON', c(255, 255, 255))
    p.line([(0, 470), (511, 470)], c(90, 200, 120))
    p.text(24, 420, 'Lines', c(255, 220, 60), 2)
    pts = [(256 + 170 * math.sin(3 * t * math.pi / 180), 270 + 120 * math.sin(2 * t * math.pi / 180)) for t in range(0, 361, 2)]
    p.line(pts, c(90, 200, 255))
    for k in range(0, 24):
        a = k * math.pi / 12
        p.line([(256, 270), (256 + 96 * math.cos(a), 270 + 96 * math.sin(a))], c(230, 90, 160))
    p.d.rectangle((40, 511 - 140, 150, 511 - 104), outline=c(255, 220, 60))
    p.text(56, 114, 'touch me', c(255, 220, 60))
    p.d.rectangle((360, 511 - 140, 470, 511 - 104), outline=c(255, 220, 60))
    p.text(384, 114, 'or me', c(255, 220, 60))
    p.text(24, 40, 'Press NEXT to go on, BACK to return.', c(255, 255, 255))
    p.text(24, 16, '>', c(90, 200, 255))
    return p.arr()


def put(b, a, x, y):
    b[y:y + a.shape[0], x:x + a.shape[1]] = a


KEYS = [('NEXT', 'Enter'), ('BACK', 'Ctrl+B'), ('HELP', 'Ctrl+H'), ('LAB', 'Ctrl+L'), ('DATA', 'Ctrl+D'), ('STOP', 'Ctrl+S'),
        ('EDIT', 'Ctrl+E'), ('ANS', 'Ctrl+A'), ('TERM', 'Ctrl+T'), ('ERASE', '← Bksp')]


def plasma(b, a, title, keys=True):
    pw = 150 if keys else 0
    cx, cy, cw, ch = O.win(b, 30, 24, 514 + pw, 538, title, True, buttons=('min', 'close'))
    put(b, a, cx, cy)
    if keys:
        x = cx + 512
        TK.rect(b, x, cy, pw, ch, O.SIDE)
        TK.rect(b, x, cy, 1, ch, (210, 214, 220))
        for k, (n, key) in enumerate(KEYS):
            TK.button(b, x + 10, cy + 10 + 34 * k, 70, n, 'normal', True, default=k == 0)
            FR.text(b, I.R, 11, x + 88, cy + 27 + 34 * k, key, I.DIM)
        yy = cy + 10 + 34 * len(KEYS) + 8
        TK.check(b, x + 10, yy, 'с SHIFT', False)
        TK.rect(b, x + 10, yy + 32, pw - 20, 1, (210, 214, 220))
        FR.text(b, I.R, 11, x + 10, yy + 54, '● на связи 00:12:40', I.OK)
        FR.text(b, I.R, 11, x + 10, yy + 72, 'касания включены', I.DIM)
    return cx, cy, cw, ch


def pl_a():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    plasma(b, lesson(), 'Плазма — Cyber1')
    O.topbar(b, 'Плазма', PM)
    return b


def pl_b():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    plasma(b, lesson(True), 'Плазма — Cyber1', keys=False)
    mx = O.topbar(b, 'Плазма', PM, open_menu='Вид')
    O.menu(b, mx, 24, [('Во весь экран', 'F11', 'normal'), ('Клавиши PLATO сбоку', '', 'normal'), None,
                       ('Цвета сервера', '', 'normal'), ('Оранжевая плазма', '', 'checked')])
    return b


def services(b, prog, menus, title, intro, rows, sel, note):
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    cx, cy, cw, ch = O.win(b, 110, 70, 560, 400, title, True, buttons=('min', 'close'))
    FR.text(b, I.R, 13, cx + 16, cy + 26, intro, I.TXT)
    TK.rect(b, cx + 16, cy + 40, cw - 32, ch - 124, I.WHITE)
    TK.frame(b, cx + 16, cy + 40, cw - 32, ch - 124, (170, 176, 186))
    for k, (n, host, what) in enumerate(rows):
        yy = cy + 42 + 40 * k
        if k == sel:
            TK.rect(b, cx + 18, yy, cw - 36, 38, I.ACC)
        c1, c2 = (I.WHITE, (214, 222, 238)) if k == sel else (I.TXT, I.DIM)
        FR.text(b, I.B, 13, cx + 28, yy + 16, n, c1)
        FR.text(b, I.R, 11, cx + 28, yy + 31, what, c2)
        FR.text(b, I.R, 11, cx + cw - 30 - FR.width(I.R, 11, host), yy + 16, host, c2)
    FR.text(b, I.R, 11, cx + 16, cy + ch - 62, note, I.DIM)
    TK.button(b, cx + 16, cy + ch - 40, 110, 'Добавить…', 'normal', True)
    TK.button(b, cx + cw - 136, cy + ch - 40, 120, 'Подключить', 'normal', True, default=True)
    O.topbar(b, prog, menus)
    return b


def pl_c():
    return services(O.desk(), 'Плазма', PM, 'Плазма', 'Службы PLATO:',
                    [('IRATA.ONLINE', 'irata.online:8005', 'Для ретрокомпьютеров; гость: guest / guest'),
                     ('Cyber1', 'cyberserv.org:8005', 'Классическая PLATO: уроки и игры 1970–80-х')], 0,
                    'Нужен модуль ESP8266. Имя и группу спрашивает сам сервер; программа их не хранит.')


# ---- viewdata: 40 x 24
VC = [(0, 0, 0), (255, 0, 0), (0, 255, 0), (255, 255, 0), (0, 0, 255), (255, 0, 255), (0, 255, 255), (255, 255, 255)]
K_, R_, G_, Y_, B_, M_, C_, W_ = range(8)


def smooth(rows):
    """a 5 x 9 glyph in its cell 6 x 10 -> 12 x 20, the diagonals rounded as the SAA5050 does"""
    g = np.zeros((12, 8), bool)
    for r, v in enumerate(rows):
        for c in range(5):
            g[r + 1, c + 1] = v >> (4 - c) & 1
    a = np.zeros((20, 12), bool)
    for r in range(10):
        for c in range(6):
            p = g[r + 1, c + 1]
            for dy in (0, 1):
                for dx in (0, 1):
                    sy, sx = (-1 if dy == 0 else 1), (-1 if dx == 0 else 1)
                    v, h, d = g[r + 1 + sy, c + 1], g[r + 1, c + 1 + sx] if 0 <= c + 1 + sx < 8 else False, \
                        g[r + 1 + sy, c + 1 + sx] if 0 <= c + 1 + sx < 8 else False
                    a[r * 2 + dy, c * 2 + dx] = p or (v and h and not d)
    return a


GL = {}


def glyph(ch):
    if ch not in GL:
        GL[ch] = smooth(BF.get(ord(ch), BF[32]))
    return GL[ch]


def page():
    cells = [[(' ', W_, K_, 0)] * 40 for _ in range(24)]      # char, fg, bg, half of a double-height row

    def t(r, c, s, fg=W_, bg=K_, dbl=False):
        for k, ch in enumerate(s):
            if c + k < 40:
                cells[r][c + k] = (ch, fg, bg, 1 if dbl else 0)
                if dbl:
                    cells[r + 1][c + k] = (ch, fg, bg, 2)
    t(0, 0, 'MALVINA', C_)
    t(0, 29, '100a', W_)
    t(0, 38, '0p', Y_)
    for r in (2, 3):
        t(r, 0, ' ' * 40, W_, B_)
    t(2, 12, 'SAMPLE PAGE', Y_, B_, True)
    pic = Image.new('L', (80, 21), 0)
    d = ImageDraw.Draw(pic)
    d.polygon([(4, 20), (22, 4), (34, 14), (46, 1), (76, 20)], fill=1)
    d.ellipse((62, 0, 71, 7), fill=2)
    m = np.asarray(pic)
    for r in range(7):
        for c in range(40):
            q = m[r * 3:r * 3 + 3, c * 2:c * 2 + 2]
            if q.any():
                cells[5 + r][c] = (tuple(int(v > 0) for v in q.flatten()), Y_ if (q == 2).any() else (G_ if r > 3 else C_), K_, 0)
    for k, (n, s) in enumerate([('1', 'News'), ('2', 'Weather'), ('3', 'Games'), ('4', 'Guest book')]):
        t(14 + k, 4, n, Y_)
        t(14 + k, 7, s, W_)
    t(20, 0, ' ' * 40, W_, R_)
    t(20, 2, '0 Index     * Command     # Next frame', W_, R_)
    t(22, 2, 'Choose:   ', C_)
    return cells


def vt(cells, cw):
    out = np.zeros((480, 480, 3), np.int32)
    for r in range(24):
        for c in range(40):
            ch, fg, bg, half = cells[r][c]
            if isinstance(ch, tuple):
                a = np.zeros((20, 12), bool)
                for k in range(6):
                    y0, y1 = (0, 6, 14, 20)[k // 2], (0, 6, 14, 20)[k // 2 + 1]
                    a[y0:y1, (k % 2) * 6:(k % 2) * 6 + 6] = ch[k]
            else:
                a = glyph(ch)
                if half:
                    a = np.repeat(a[:10] if half == 1 else a[10:], 2, 0)
            out[r * 20:r * 20 + 20, c * 12:c * 12 + 12] = np.where(a[..., None], VC[fg], VC[bg])
    out[22 * 20 + 18:22 * 20 + 20, 12 * 12:13 * 12] = VC[W_]
    if cw == 16:
        im = Image.fromarray(out.astype(np.uint8)).resize((640, 480), Image.BILINEAR)
        out = np.asarray(im).astype(np.int32)
    return out


def vwin(cw, menu=False):
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    w = 40 * cw
    cx, cy, _, ch = O.win(b, (800 - w) // 2 - 20, 26, w + 2, 25 + 480 + 26 + 1, 'Видеотекс — Telstar', True, buttons=('min', 'close'))
    put(b, vt(page(), cw), cx, cy)
    TK.rect(b, cx, cy + 480, w, 1, (200, 204, 212))
    FR.text(b, I.R, 11, cx + 8, cy + 498, '● Telstar, 00:03:10', I.OK)
    s = 'Enter — #    Home — начало    F5 — ещё раз' if cw == 12 else 'Enter — #    Home — начало (*0#)    F5 — ещё раз (*00#)    F2 — скрытое'
    FR.text(b, I.R, 11, cx + w - 8 - FR.width(I.R, 11, s), cy + 498, s, I.DIM)
    mx = O.topbar(b, 'Видеотекс', VM, open_menu='Страница' if menu else None)
    if menu:
        O.menu(b, mx, 24, [('Начало', 'Home', 'normal'), ('Назад', 'Alt+←', 'normal'), ('Показать ещё раз', 'F5', 'normal'),
                           ('Номер страницы…', 'Ctrl+G', 'hover'), None, ('Показать скрытое', 'F2', 'normal'), None,
                           ('Сохранить картинкой…', 'Ctrl+S', 'normal')], w=250)
    return b


def vt_c():
    return services(O.desk(), 'Видеотекс', VM, 'Видеотекс', 'Службы видеотекса:',
                    [('NXtel', 'nx.nxtel.org:23280', 'Сообщество ZX Spectrum Next'),
                     ('Telstar', 'glasstty.com:6502', 'Новости, погода, статьи'),
                     ('TeeFax', 'teletext.matrixnetwork.co.uk:6502', 'Телетекст, который ведут любители'),
                     ('CCl4', 'fish.ccl4.org:23', 'Доска 1986 года; юмор для взрослых')], 0,
                    'Нужен модуль ESP8266. Свои службы — «Добавить…»: имя, адрес, порт.')


def main():
    O.sheet('О46, эскиз: «Плазма» (PLATO) и «Видеотекс» (800×600, 1:1); страницы на экранах придуманы для эскиза',
            [('A. Плазма: экран 512×512 точка в точку, клавиши PLATO сбоку; щелчок по экрану — касание', pl_a()),
             ('B. Плазма: меню «Вид», оранжевый экран как у терминалов 1970-х, без клавиш сбоку', pl_b()),
             ('C. Плазма: выбор службы при запуске', pl_c()),
             ('D. Видеотекс: выбор службы при запуске', vt_c()),
             ('E. Видеотекс, вариант 1: клетка 12×20, точка в точку (480×480)', vwin(12)),
             ('F. Видеотекс, вариант 2: клетка 16×20, пропорции телевизора (640×480); меню «Страница»', vwin(16, True))],
            ['Плазма: окно занимает всю высоту между верхней строкой и Dock (24–562), поэтому строки состояния снизу нет — она сбоку. Размер окна не меняется.',
             'Плазма: клавиши Ctrl+буква — как в PLATOTerm; с Shift — вторые (SHIFT-NEXT и другие). «с SHIFT» — то же для кнопок мышью.',
             'Видеотекс: знаки как у микросхемы SAA5050 (шрифт Bedstead, CC0); мигание, двойная высота, скрытый текст. Клавиша # — Enter, * — как есть.',
             'Обе: меню «Программы» → «Интернет»; отдельные программы в «Каталоге».'],
            'o46-online.png')


if __name__ == '__main__':
    main()
