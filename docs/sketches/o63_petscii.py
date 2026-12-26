#!/usr/bin/env python3
"""О63 (proposed): PETSCII (Commodore 64) and ATASCII (Atari 8-bit) in «BBS». Writes o63-petscii.png.
The screens shown are made up here, not any BBS's own. Glyphs: o63-fonts.json (its "from" says whose).
With a path to a json of the machines' own shapes as the argument the strip below shows them beside ours."""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o49_bbs as B   # noqa: E402

I, O, TK, FR = B.I, B.O, B.TK, B.FR
G = json.load(open(os.path.join(HERE, 'o63-fonts.json')))
PEPTO = [0x000000, 0xFFFFFF, 0x68372B, 0x70A4B2, 0x6F3D86, 0x588D43, 0x352879, 0xB8C76F,
         0x6F4F25, 0x433900, 0x9A6759, 0x444444, 0x6C6C6C, 0x9AD284, 0x6C5EB5, 0x959595]
PAL = [(c >> 16, c >> 8 & 255, c & 255) for c in PEPTO]
ATARI = ((0x7C, 0xAE, 0xF0), (0x0A, 0x32, 0x86))
QUART = {0: 0x20, 1: 0x7E, 2: 0x7C, 4: 0x7B, 8: 0x6C, 5: 0x61, 12: 0x62, 9: 0x7F}  # quarters of a place: 1 2 / 4 8 -> C64 screen codes


def glyph(font, n):
    g = bytes.fromhex(font[n * 16:n * 16 + 16])
    return np.array([[v >> (7 - k) & 1 for k in range(8)] for v in g], bool)


class Screen:
    """40 columns; a place: its glyph, the colour, reversed"""
    def __init__(self, font, rows):
        self.font, self.rows = font, rows
        self.c = [[(32, 15, 0)] * 40 for _ in range(rows)]

    def p(self, r, c, n, fg=15, rv=0):
        if 0 <= c < 40 and 0 <= r < self.rows:
            self.c[r][c] = (n, fg, rv)

    def arr(self, pal=None, cur=None):
        ink, ground = pal or (None, PAL[0])
        a = np.zeros((200, 320, 3), np.int32)
        a[:] = ground
        o = (25 - self.rows) * 4
        for r in range(self.rows):
            for c in range(40):
                n, fg, rv = self.c[r][c]
                m = glyph(self.font, n) ^ bool(rv) ^ (cur == (r, c))
                a[o + r * 8:o + r * 8 + 8, c * 8:c * 8 + 8] = np.where(m[..., None], ink or PAL[fg], ground)
        return np.repeat(np.repeat(a, 2, 0), 2, 1)


def pet(s, r, c, t, fg=15, rv=0):
    for k, ch in enumerate(t):
        o = ord(ch)
        s.p(r, c + k, o - 0x60 if ch.islower() else o if ch.isupper() else o - 0x40 if ch in '@[]' else o, fg, rv)


def ata(s, r, c, t, rv=0):
    for k, ch in enumerate(t):
        s.p(r, c + k, ord(ch), 0, rv)


def banner(s, r0, c0, word, cols):
    """letters of quarters of a place, from the font's own bits"""
    for k, ch in enumerate(word):
        g = glyph(G['atascii'], ord(ch))
        for r in range(4):
            for c in range(4):
                q = sum(int(g[r * 2 + (b >> 1), c * 2 + (b & 1)]) << b for b in range(4))
                s.p(r0 + r, c0 + k * 4 + c, QUART.get(q, QUART.get(15 - q)), cols[r], q not in QUART)


def box(s, r, c, w, h, corners, hor, ver, fg=15):
    for k in range(1, w - 1):
        s.p(r, c + k, hor, fg)
        s.p(r + h - 1, c + k, hor, fg)
    for k in range(1, h - 1):
        s.p(r + k, c, ver, fg)
        s.p(r + k, c + w - 1, ver, fg)
    for n, (y, x) in zip(corners, ((0, 0), (0, w - 1), (h - 1, 0), (h - 1, w - 1))):
        s.p(r + y, c + x, n, fg)


MENU = (('M', 'Messages'), ('F', 'Files'), ('G', 'Games'), ('C', 'Chat'), ('Q', 'Quit'))


def commodore():
    s = Screen(G['pet_lower'], 25)
    for c in range(40):
        s.p(0, c, 32, (2, 8, 7, 5, 14)[c // 8], 1)
    banner(s, 2, 6, 'MALVINA', [1, 7, 10, 2])
    pet(s, 7, 9, 'a board in 40 columns', 12)
    box(s, 9, 2, 18, 9, (0x70, 0x6E, 0x6D, 0x7D), 0x40, 0x5D, 14)
    box(s, 9, 21, 17, 9, (0x70, 0x6E, 0x6D, 0x7D), 0x40, 0x5D, 14)
    for k, (key, name) in enumerate(MENU):
        s.p(11 + k, 4, 0x61, 3, 1)
        pet(s, 11 + k, 5, key, 3, 1)
        s.p(11 + k, 6, 0x61, 3)
        pet(s, 11 + k, 8, name, 1 if k == 0 else 15)
    for k, w in enumerate((1, 3, 5, 7, 9)):                 # a tree
        c = 29 - w // 2
        for x in range(w):
            s.p(10 + k, c + x, 0x66 if (x + k) % 3 == 0 else 32, (5, 13)[(x + k) % 2], 0 if (x + k) % 3 == 0 else 1)
    s.p(15, 29, 32, 9, 1)
    pet(s, 16, 24, 'open always', 7)
    for c in range(40):
        s.p(19, c, 0x62, (6, 14)[c % 2])
    pet(s, 21, 2, 'Command', 13)
    pet(s, 21, 10, '(? = help):', 12)
    return s


def atari():
    s = Screen(G['atascii'], 24)
    for c in range(40):
        s.p(0, c, 32, 0, 1)
    ata(s, 0, 9, 'MALVINA  Atari  board', 1)
    q = {0: (32, 0), 1: (0x0C, 0), 2: (0x0B, 0), 4: (0x0F, 0), 8: (0x09, 0), 5: (0x19, 0), 12: (0x15, 0)}
    for k, ch in enumerate('MALVINA'):                      # the Atari has no place of two opposite quarters
        g = glyph(G['atascii'], ord(ch))
        for r in range(4):
            for c in range(4):
                v = sum(int(g[r * 2 + (b >> 1), c * 2 + (b & 1)]) << b for b in range(4))
                n, rv = q[v] if v in q else (q[15 - v][0], 1) if 15 - v in q else (0x06 if v == 6 else 0x07, 0)
                s.p(2 + r, 6 + k * 4 + c, n, 0, rv)
    box(s, 8, 4, 32, 9, (0x11, 0x05, 0x1A, 0x03), 0x12, 0x7C)
    for k, (key, name) in enumerate(MENU):
        ata(s, 10 + k, 7, key, 1)
        ata(s, 10 + k, 9, name)
    for k, n in enumerate((0x00, 0x60, 0x10, 0x7B, 0x14)):
        s.p(10 + k, 22, n, 0)
        for x in range(9 - k):
            s.p(10 + k, 24 + x, 32, 0, 1)
    ata(s, 18, 4, 'Two colours, 24 lines,')
    ata(s, 19, 4, 'inverse', 1)
    ata(s, 19, 12, 'and pictures of lines')
    ata(s, 22, 2, 'Selection:')
    return s


BOOK = [('Telehack', 'telehack.com:23', 'Сеть 1980-х; наберите aquarium, rain или rockets', ()),
        ('RetroCampus', 'bbs.retrocampus.com:6510', 'Новости, Википедия, игры в 40 колонок; без входа', ('PETSCII',)),
        ('Atari BBS Gateway', 'ataribbs.ddns.net:6502', 'Дверь к нескольким станциям на Atari; без входа', ('ATASCII',)),
        ('OldChat', 'bbs.oldchat.ru:23', 'По-русски; гость: Guest', ('CP866',)),
        ('Hobbit Station', 'wfido.ru:1234', 'По-русски; работает на Pentagon 512', ('CP866',))]


def cell_book():
    keep, B.BOOK = B.BOOK, BOOK
    b = B.cell_book()
    B.BOOK = keep
    return b


def cell_pet():
    b = B.desk()
    B.session(b, commodore().arr(cur=(21, 22)), 'пример', '● на связи 00:01:10', 'PETSCII 40×25    F11 — во весь экран')
    O.topbar(b, 'BBS', B.MENUS)
    return b


def cell_ata():
    b = B.desk()
    B.session(b, atari().arr(ATARI, (22, 13)), 'пример', '● на связи 00:00:42', 'ATASCII 40×24    F11 — во весь экран')
    O.topbar(b, 'BBS', B.MENUS)
    return b


def cell_view():
    b = B.desk()
    B.session(b, commodore().arr(cur=(21, 22)), 'пример', '● на связи 00:02:05', 'PETSCII 40×25    F11 — во весь экран')
    mx = O.topbar(b, 'BBS', B.MENUS, open_menu='Вид')
    O.menu(b, mx, 24, [('Во весь экран', 'F11', 'normal'), None, ('Кодировка: CP437', '', 'normal'), ('Кодировка: CP866', '', 'normal'),
                       ('Кодировка: KOI8-R', '', 'normal'), ('Кодировка: UTF-8', '', 'normal'), None,
                       ('PETSCII (Commodore 64)', '', 'checked'), ('ATASCII (Atari)', '', 'normal'), None,
                       ('Показать прокрученное', 'Shift+PgUp', 'normal')], w=290)
    return b


def strip(other):
    s = np.full((136, 2 * O.W + 10, 3), 255, np.int32)
    sets = [('Буквы 1 (предложено): Unscii — открытый набор, обе машины одинаковы', G)]
    if other:
        sets.append(('Буквы 2: формы самих машин — точнее, но это рисунок из их ПЗУ', other))
    for k, (cap, f) in enumerate(sets):
        x = k * (O.W + 10)
        FR.text(s, I.R, 13, x, 16, cap, I.TXT)
        p = Screen(f['pet_lower'], 25)
        pet(p, 0, 1, 'Messages Files Games 0123456789 &?!', 1)
        pet(p, 1, 1, 'The quick brown fox jumps, WXYZ', 7)
        for j, n in enumerate((0x41, 0x53, 0x5A, 0x58, 0x70, 0x72, 0x6E, 0x6B, 0x5B, 0x73, 0x66, 0x5F, 0x61, 0x62, 0x6C, 0x7F)):
            q = Screen(f['pet_upper'], 25)
            q.p(0, 0, n)
            p.p(2, 1 + j * 2, 32)
            glyphs.append((k, j, q.arr()[:16, :16]))
        t = Screen(f['atascii'], 25)
        ata(t, 0, 1, 'Messages Files Games 0123456789 &?!')
        ata(t, 1, 1, 'The quick brown fox jumps, WXYZ', 0)
        a = np.concatenate([p.arr()[:52], t.arr(ATARI)[:44]])
        for kk, j, q in glyphs:
            if kk == k:
                a[34:50, 16 + j * 32:32 + j * 32] = q
        B.put(s, a, x, 28)
    return s


glyphs = []


def main():
    other = json.load(open(sys.argv[1])) if len(sys.argv) > 1 else None
    O.sheet('О63, эскиз: PETSCII и ATASCII в «BBS» (800×600, 1:1); экраны станций придуманы для эскиза',
            [('A. Список: у станций метка вида', cell_book()),
             ('B. PETSCII: 40×25, точка вдвое больше, 16 цветов Commodore 64', cell_pet()),
             ('C. ATASCII: 40×24, два цвета Atari; окно того же размера', cell_ata()),
             ('D. Меню «Вид»; тот же выбор — в «Добавить…» и «Изменить…»', cell_view())],
            ['Клавиши — как у самих машин: Return, удаление, стрелки, Home; у Commodore ещё F1–F8. Регистр букв переводит программа.',
             'Выбор вида посреди связи начинает экран заново. ZMODEM, RIP и NAPLPS в этих видах выключены: их байты здесь — обычные знаки.',
             'Копирование, вставка и прокрученное работают, как в ANSI; знаки графики копируются как Unicode, если он есть.'],
            'o63-petscii.png', strip(other))


if __name__ == '__main__':
    main()
