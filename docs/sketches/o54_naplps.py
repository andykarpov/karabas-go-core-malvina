#!/usr/bin/env python3
"""О54 (proposed): «BBS» 1.3, NAPLPS. Writes o54-naplps.png. The service shown is made up here. The letters: o54-fonts.json, Terminus
(OFL, its "from" says whose); "--fonts" makes it anew from the console fonts of the Ubuntu package console-setup-linux."""
import gzip
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o49_bbs as B      # noqa: E402

I, O, TK, FR = B.I, B.O, B.TK, B.FR
W, H = 640, 480                                      # the unit screen: X 0 .. 1, Y 0 .. 0.78125
SIZES = {'8x16': 'Uni2-TerminusBold16', '12x24': 'Uni2-TerminusBold24x12', '14x28': 'Uni2-TerminusBold28x14', '16x32': 'Uni2-TerminusBold32x16'}
SMALL, NORMAL, MEDIUM, TALL, DOUBLE = (8, 24), (16, 24), (20, 29), (16, 48), (32, 48)      # the character fields of the standard, in dots


def make_fonts():
    f = {'from': 'Terminus Font, Copyright (c) 2010 Dimitar Toshkov Zhekov, with Reserved Font Name "Terminus Font", SIL Open Font License 1.1; from the package console-setup'}
    for k, n in SIZES.items():
        d = gzip.open('/usr/share/consolefonts/%s.psf.gz' % n).read()
        o, bs, h = (4, d[3], d[3]) if d[:2] == b'\x36\x04' else (lambda q: (q[2], q[5], q[6]))(struct.unpack('<8I', d[:32]))
        assert h == int(k.split('x')[1])
        f[k] = {chr(c): d[o + bs * c:o + bs * c + bs].hex() for c in range(33, 127)}
    json.dump(f, open(os.path.join(HERE, 'o54-fonts.json'), 'w'), separators=(',', ':'))


def default_map():
    """Figure 25 of the standard: eight greys, eight hues; (g, r, b) of three bits"""
    m = [(k, k, k) for k in range(8)] + [(0, 0, 7), (0, 5, 7), (0, 7, 4), (2, 7, 0), (7, 7, 0), (7, 2, 0), (7, 0, 4), (5, 0, 7)]
    return [tuple(v * 255 // 7 for v in (r, g, b)) for g, r, b in m]


def rgb(r, g, b):
    return tuple(v * 255 // 7 for v in (r, g, b))


class Page:
    def __init__(self, F, bg=(0, 0, 0)):
        self.F = F
        self.im = Image.new('RGB', (W, H), bg)
        self.d = ImageDraw.Draw(self.im)

    def text(self, x, y, s, col, size=NORMAL, bg=None):
        """x, y: the top left of the first field; the largest letters that go in, once or twice as large if they can"""
        w, h = size
        fit = [(max(w // gw, h // gh) > 2, -gw * (w // gw) * gh * (h // gh), gw, gh) for gw, gh in (map(int, k.split('x')) for k in SIZES) if gw <= w and gh <= h]
        gw, gh = min(fit)[2:]
        for k, ch in enumerate(s):
            if bg:
                self.d.rectangle((x + k * w, y, x + k * w + w - 1, y + h - 1), fill=bg)
            if ch == ' ':
                continue
            m = np.unpackbits(np.frombuffer(bytes.fromhex(self.F['%dx%d' % (gw, gh)][ch]), np.uint8).reshape(gh, -1), axis=1)[:, :gw]
            m = np.repeat(np.repeat(m, h // gh, 0), w // gw, 1) * 255
            self.im.paste(col, (x + k * w + (w - m.shape[1]) // 2, y + (h - m.shape[0]) // 2), Image.fromarray(m.astype(np.uint8)))

    def hatch(self, box, col, sx, sy):
        for x in range(box[0], box[2], 2 * sx) if sx else ():
            self.d.rectangle((x, box[1], x + sx - 1, box[3]), fill=col)
        for y in range(box[1], box[3], 2 * sy) if sy else ():
            self.d.rectangle((box[0], y, box[2], y + sy - 1), fill=col)

    def arr(self):
        return np.asarray(self.im).astype(np.int32)


BLUE, SKY, SEA, SUN, SAND, LEAF = rgb(0, 0, 4), rgb(1, 4, 7), rgb(0, 2, 5), rgb(7, 6, 1), rgb(6, 5, 3), rgb(1, 5, 1)
WHITE, GREY, RED, ROOF = rgb(7, 7, 7), rgb(5, 5, 5), rgb(7, 1, 1), rgb(6, 2, 1)


def head(p, s, right=''):
    p.d.rectangle((0, 0, W, 23), fill=BLUE)
    p.text(16, 0, s, WHITE)
    p.text(W - 16 - 16 * len(right), 0, right, SUN)


def foot(p, s):
    p.d.line((0, H - 27, W, H - 27), fill=SKY, width=2)
    p.text(16, H - 24, s, GREY)


def picture(p, x, y, w, h):
    """a bay with a light: polygons, arcs, a pattern"""
    c = Image.new('RGB', (w, h), SKY)
    d = ImageDraw.Draw(c)
    d.ellipse((w * .62, h * .10, w * .62 + h * .26, h * .36), fill=SUN)
    d.polygon([(0, h * .62), (w * .18, h * .38), (w * .32, h * .52), (w * .5, h * .30), (w * .78, h * .62)], fill=rgb(4, 2, 6))
    d.polygon([(w * .5, h * .30), (w * .56, h * .373), (w * .5, h * .40), (w * .455, h * .362)], fill=WHITE)
    d.rectangle((0, h * .62, w, h), fill=SEA)
    for k in range(5):
        d.line((w * (.08 + .17 * k), h * (.70 + .05 * (k % 3)), w * (.17 + .17 * k), h * (.70 + .05 * (k % 3))), fill=SKY, width=2)
    d.polygon([(w * .52, h), (w * .70, h * .74), (w, h * .68), (w, h)], fill=LEAF)
    d.polygon([(w * .80, h * .74), (w * .825, h * .34), (w * .895, h * .34), (w * .92, h * .74)], fill=WHITE)
    for k in (.44, .60):
        d.rectangle((w * .812, h * k, w * .908, h * (k + .06)), fill=RED)
    d.rectangle((w * .82, h * .26, w * .90, h * .34), fill=SUN)
    d.pieslice((w * .81, h * .18, w * .91, h * .34), 180, 360, fill=ROOF)
    d.polygon([(w * .14, h * .80), (w * .40, h * .80), (w * .35, h * .90), (w * .19, h * .90)], fill=ROOF)
    d.polygon([(w * .27, h * .50), (w * .27, h * .77), (w * .40, h * .77)], fill=WHITE)
    d.polygon([(w * .255, h * .54), (w * .255, h * .77), (w * .16, h * .77)], fill=SAND)
    p.im.paste(c, (x, y))


def menu_page(F):
    p = Page(F)
    p.d.rectangle((0, 0, W, 95), fill=BLUE)
    p.text(16, 10, 'MALVINA', SUN, DOUBLE)
    p.text(16, 62, 'videotex service', WHITE)
    p.text(W - 16 - 16 * 10, 62, '24 DEC 26', WHITE)
    for k, s in enumerate(('News', 'Weather', 'Pictures', 'Games', 'Letters')):
        y = 124 + 48 * k
        p.d.rectangle((16, y - 4, 16 + 31, y + 27), fill=BLUE)
        p.text(24, y, str(k + 1), SUN)
        p.text(64, y, s, WHITE)
    picture(p, 256, 116, 368, 240)
    p.d.rectangle((256, 116, 623, 355), outline=WHITE, width=2)
    p.text(16, 384, 'Merry Christmas to all callers!', rgb(2, 7, 2))
    foot(p, 'Choose 1-5   0 Goodbye')
    return p.arr()


def weather_page(F):
    p = Page(F)
    head(p, 'WEATHER: THE BAY', '1/3')
    y0 = 330
    t = [3, 5, 6, 2, -1, -3, 1]
    for k in range(-1, 3):
        y = y0 - 32 * k * 2
        p.d.line((80, y, 612, y), fill=GREY if k else WHITE, width=1 if k else 2)
        p.text(16, y - 12, '%3d' % (4 * k), GREY, (16, 24))
    for k, v in enumerate(t):
        x = 92 + 75 * k
        a, b = sorted((y0, y0 - 16 * v))
        if v > 0:
            p.d.rectangle((x, a, x + 47, b), fill=rgb(7, 3, 1))
        else:
            p.hatch((x, a, x + 47, b), SKY, 0, 3)
            p.d.rectangle((x, a, x + 47, b), outline=SKY, width=2)
        p.text(x + 8, 408, 'ThFrSaSuMoTuWe'[2 * k:2 * k + 2], WHITE)
    p.text(16, 48, 'NOW', SUN, TALL)
    p.text(80, 48, '3C', WHITE, DOUBLE)
    p.text(168, 48, 'Light rain,', WHITE)
    p.text(168, 72, 'wind W 12 km/h', WHITE)
    c = (560, 74)
    p.d.ellipse((c[0] - 34, c[1] - 34, c[0] + 34, c[1] + 34), outline=WHITE, width=2)
    a = math.radians(10)
    at = lambda r, t: (c[0] + r * math.cos(a + t), c[1] + r * math.sin(a + t))
    p.d.line([at(-26, 0), at(10, 0)], fill=RED, width=5)
    p.d.polygon([at(28, 0), at(14, 1.1), at(14, -1.1)], fill=RED)
    foot(p, '9 Next   7 Menu   0 Top')
    return p.arr()


def view_page(F):
    p = Page(F, SKY)
    picture(p, 0, 0, W, H)
    p.text(24, 24, 'THE OLD LIGHT', WHITE, MEDIUM)
    p.text(24, 60, 'drawn by hand, 1984', WHITE, SMALL)
    return p.arr()


def on(b, a, title='пример', state='● на связи 00:01:15', info='NAPLPS    F11 — во весь экран'):
    cx, cy, _, _ = O.win(b, 60, 28, W + 2, 25 + H + 27, 'BBS — ' + title, True, buttons=('min', 'close'))
    B.put(b, a, cx, cy)
    TK.rect(b, cx, cy + H, W, 1, (200, 204, 212))
    FR.text(b, I.R, 11, cx + 8, cy + H + 18, state, I.OK if state[0] == '●' else I.DIM)
    FR.text(b, I.R, 11, cx + W - 8 - FR.width(I.R, 11, info), cy + H + 18, info, I.DIM)


def cells(F):
    a = B.desk()
    on(a, menu_page(F))
    O.topbar(a, 'BBS', B.MENUS)

    w = B.desk()
    on(w, weather_page(F))
    O.topbar(w, 'BBS', B.MENUS)

    m = B.desk()
    on(m, menu_page(F))
    mx = O.topbar(m, 'BBS', B.MENUS, open_menu='Вид')
    O.menu(m, mx, 24, [('Во весь экран', 'F11', 'normal'), None, ('Графика RIP', '', 'checked'), ('Пропорции 4:3', '', 'disabled'),
                       ('Графика NAPLPS', '', 'checked'), None,
                       ('Кодировка: CP437', '', 'disabled'), ('Кодировка: CP866', '', 'disabled'), ('Кодировка: KOI8-R', '', 'disabled'),
                       ('Кодировка: UTF-8', '', 'disabled'), None, ('Мигание', '', 'checked'),
                       ('Показать прокрученное', 'Shift+PgUp', 'disabled')], w=290)

    book = B.BOOK
    B.BOOK = book[:5] + [('The Teletext', 'videotex.teletext.ca:1983', 'Новости и погода Монреаля', ('NAPLPS',))] + book[5:6]
    s = B.cell_book()
    B.BOOK = book

    v = B.desk()
    on(v, view_page(F), 'LIGHT.NAP', 'без связи', 'пауза 2 с    пробел — дальше    F5 — сначала')
    O.topbar(v, 'BBS', B.MENUS)

    f = np.zeros((O.H, O.W, 3), np.int32)
    B.put(f, menu_page(F), (O.W - W) // 2, (O.H - H) // 2)
    return [('A. Страница службы: 640×480, 40 знаков в 20 строк', a),
            ('B. Числа и рисунок вместе; узор, дуги, буквы разных размеров', w),
            ('C. «Вид»: графика NAPLPS — для каждой BBS; кодировки в ней не действуют', m),
            ('D. Список: новая закладка с меткой NAPLPS', s),
            ('E. Файл → «Открыть картинку…»: .nap с карты, без связи', v),
            ('F. F11: та же картинка точка в точку посередине экрана', f)]


def strip(F):
    s = np.full((262, 2 * O.W + 10, 3), 255, np.int32)
    FR.text(s, I.R, 13, 0, 16, 'Буквы — Terminus Bold (OFL), 1:1: пять размеров стандарта. Другие размеры — ближайшие меньшие буквы, целое число раз. Справа — 16 цветов по умолчанию', I.TXT)
    p = Page(F)
    p.im = Image.new('RGB', (2 * O.W + 10, 232))
    p.d = ImageDraw.Draw(p.im)
    y = 8
    for n, z in (('SMALL', SMALL), ('NORMAL', NORMAL), ('MEDIUM', MEDIUM), ('DOUBLE HEIGHT', TALL), ('DOUBLE SIZE', DOUBLE)):
        p.text(16, y, n + ' %dx%d' % z, GREY, SMALL)
        p.text(200, y, 'The quick brown fox jumps 0123456789'[:999 if z[0] < 32 else 30], WHITE, z)
        y += z[1] + 12
    for k, c in enumerate(default_map()):
        x, yy = 1200 + 48 * (k % 8), 40 + 64 * (k // 8)
        p.d.rectangle((x, yy, x + 43, yy + 43), fill=c, outline=rgb(3, 3, 3))
    s[26:26 + 232] = np.asarray(p.im)
    return s


def main():
    if sys.argv[1:] == ['--fonts']:
        make_fonts()
        return
    F = json.load(open(os.path.join(HERE, 'o54-fonts.json')))
    O.sheet('О54, эскиз: «BBS» 1.3 — графика NAPLPS (800×600, 1:1); служба придумана для эскиза', cells(F),
            ['Переключается само: служба шлёт ESC % A — текст сменяется картинкой, ESC % @ — возвращается текст. Окно меняет высоту один раз, как у RIP.',
             'Управление — с клавиатуры: цифры и Enter уходят службе. Кнопок под мышь в NAPLPS нет.',
             'Размер один: 640×480, как на телевизоре 4:3 и в просмотрщиках для DOS; окно — той же высоты, что RIP в пропорциях 4:3.',
             'Файл → «Открыть картинку…» — один пункт для .rip и .nap. Паузы и мигание — как задал автор; пробел пропускает паузу.'],
            'o54-naplps.png', strip(F))


if __name__ == '__main__':
    main()
