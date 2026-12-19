#!/usr/bin/env python3
"""О21.9 sketch for approval: «Крестики-нолики», the window of o21_gomoku.py, the ready hand-drawn marks of KDE Bovo
(sdk/apps/gomoku/pieces/scribble) on squared paper:
    o21-tictac.png  A: «Новая игра» with the rules; B: 3x3 against the computer; C: nine fields over the net; D: two here,
                    the vanishing marks; E: the end, the three marked; F: the marks by size, the icon
    python3 docs/sketches/o21_tictac.py  ->  docs/sketches/o21-tictac.png"""
import io
import os
import random
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from PIL import Image, ImageDraw
import o21_gomoku as M
from o21_gomoku import H, O, G, OD, FR, TK, DK, DS, R, B, TXT, PAGE, LINE, DIM, MENUS, PAPER, PLINE, ctext

INK = (92, 108, 148)
OPEN, WON, GOLD = (226, 244, 220), (186, 226, 162), (214, 160, 40)
NAME = 'Крестики-нолики'
LINES = [(0, 1, 2), (3, 4, 5), (6, 7, 8), (0, 3, 6), (1, 4, 7), (2, 5, 8), (0, 4, 8), (2, 4, 6)]


art, cache = {}, {}


def whole(p, v):
    """one mark with the whole width of its line (rsvg's --export-id cuts half of it off at the edges)"""
    if (p, v) not in art:
        t = ET.parse(os.path.join(M.PIECES, 'scribble', 'theme.svg'))
        r = t.getroot()
        for up in list(r.iter()):
            for e in list(up):
                if re.fullmatch('[xo][1-5]', e.get('id', '')) and e.get('id') != 'xo'[p] + str(v):
                    up.remove(e)
        r.set('viewBox', '424 786 62 32')   # where the ten lie on the sheet
        r.set('width', '3968')
        r.set('height', '2048')
        q = subprocess.run(['rsvg-convert', '-'], input=ET.tostring(r), check=True, stdout=subprocess.PIPE).stdout
        q = Image.open(io.BytesIO(q)).convert('RGBA')
        q = q.crop(q.getchannel('A').getbbox())
        s = max(q.size)
        im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
        im.paste(q, ((s - q.width) // 2, (s - q.height) // 2))
        art[p, v] = im
    return art[p, v]


def mark(p, n, v=1, faint=0):
    if (p, n, v) not in cache:
        im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
        k = n - 6 if n > 30 else n - 2
        im.paste(whole(p, v).resize((k, k), Image.LANCZOS), ((n - k) // 2, (n - k) // 2))
        cache[p, n, v] = DS.to4444(im)
    im = cache[p, n, v]
    if faint:
        im = im.copy()
        im.putalpha(im.getchannel('A').point(lambda a: a * faint // 100))
        im = DS.to4444(im)
    return im


def three(at, p):
    """at: a field's nine squares from the top left; the three in a row or ()"""
    for q in LINES:
        if all(at.get(k) == p for k in q):
            return q
    return ()


def paper(b, x, y, grid=True):
    TK.rect(b, x, y, 400, 400, PAPER)
    for k in range(20, 400, 20) if grid else ():
        TK.rect(b, x + k, y, 1, 400, PLINE)
        TK.rect(b, x, y + k, 400, 1, PLINE)
    TK.frame(b, x - 1, y - 1, 402, 402, (70, 54, 40), cut=False)


def small(b, x, y, log, won=(), ghost=None, fade=None, last=True):
    """3x3, the squares 120; log: (square, side), those still there"""
    paper(b, x, y)
    for q in won:
        TK.rect(b, x + 20 + q % 3 * 120 + 2, y + 20 + q // 3 * 120 + 2, 117, 117, WON)
    for k in (1, 2):
        TK.rect(b, x + 19 + k * 120, y + 20, 3, 361, INK)
        TK.rect(b, x + 20, y + 19 + k * 120, 361, 3, INK)
    for i, (q, p) in enumerate(log):
        px, py = x + 20 + q % 3 * 120, y + 20 + q // 3 * 120
        DS.put(b, mark(p, 104, (q * 2 + p) % 5 + 1, 30 if q == fade else 0), px + 9, py + 9)
        if last and not won and i == len(log) - 1:
            for d in (6, 7):
                TK.frame(b, px + d, py + d, 121 - 2 * d, 121 - 2 * d, GOLD, cut=False)
    if ghost:
        q, p = ghost
        DS.put(b, mark(p, 104, 1, 45), x + 29 + q % 3 * 120, y + 29 + q // 3 * 120)
    for k in range(3):
        ctext(b, R, 12, x + 80 + k * 120, y + 415, 'abc'[k], DIM)
        ctext(b, R, 12, x - 11, y + 84 + k * 120, str(3 - k), DIM)


class Nine:
    """nine fields: a move's square names the field of the answer; a field won or full: anywhere"""
    def __init__(self, seed):
        self.rnd = random.Random(seed)
        self.f = [{} for _ in range(9)]
        self.won, self.log, self.next = {}, [], None

    def fields(self):
        return [self.next] if self.next is not None else [k for k in range(9) if k not in self.won and len(self.f[k]) < 9]

    def play(self, n):
        for _ in range(n):
            p = len(self.log) % 2
            best = None
            for k in self.fields():
                for q in range(9):
                    if q in self.f[k]:
                        continue
                    s = self.rnd.random() + (2 if three({**self.f[k], q: p}, p) else 0) + (1 if three({**self.f[k], q: 1 - p}, 1 - p) else 0)
                    best = max(best or (-1,), (s, k, q))
            if not best:
                return self
            s, k, q = best
            self.f[k][q] = p
            if three(self.f[k], p):
                self.won[k] = p
            self.log.append((k, q, p))
            self.next = q if q not in self.won and len(self.f[q]) < 9 else None
            if three(self.won, p):
                return self
        return self

    def text(self):
        return ['abcdefghi'[k % 3 * 3 + q % 3] + str(9 - k // 3 * 3 - q // 3) for k, q, p in self.log]


def nine(b, x, y, g):
    paper(b, x, y, False)
    at = lambda k: (x + 11 + k % 3 * 132, y + 11 + k // 3 * 132)        # noqa: E731
    for k in range(9):
        fx, fy = at(k)
        TK.rect(b, fx - 3, fy - 3, 121, 121, OPEN if k in g.fields() else PAPER)
        for j in (1, 2):
            TK.rect(b, fx + j * 38, fy, 1, 115, INK)
            TK.rect(b, fx, fy + j * 38, 115, 1, INK)
        for q, p in g.f[k].items():
            DS.put(b, mark(p, 36, (k + q) % 5 + 1, 25 if k in g.won else 0), fx + q % 3 * 38 + 2, fy + q // 3 * 38 + 2)
        if k in g.won:
            DS.put(b, mark(g.won[k], 112, 5 if g.won[k] == 0 else 4), fx + 1, fy + 1)
    for j in (1, 2):
        TK.rect(b, x + 1 + j * 132, y + 8, 3, 384, INK)
        TK.rect(b, x + 8, y + 1 + j * 132, 384, 3, INK)
    k, q, p = g.log[-1]
    fx, fy = at(k)
    for d in (1, 2):
        TK.frame(b, fx + q % 3 * 38 + d, fy + q // 3 * 38 + d, 39 - 2 * d, 39 - 2 * d, GOLD, cut=False)
    for j in range(9):
        c = 11 + j // 3 * 132 + j % 3 * 38 + 19
        ctext(b, R, 12, x + c, y + 415, 'abcdefghi'[j], DIM)
        ctext(b, R, 12, x - 11, y + c + 4, str(9 - j), DIM)


def rows(t, n=14):
    return [(i // 2 + 1, t[i], t[i + 1] if i + 1 < len(t) else '') for i in range(0, len(t), 2)][-n:]


def sq(q):
    return 'abc'[q % 3] + str(3 - q // 3)


def view(b, draw, text, status, me, opp, state, btn, names, title=NAME, rown=14, **kw):
    cx, cy, cw, ch = H.chess_win(b, status, me, opp, state, title, **kw)
    draw(b, cx + 24, cy + 44)
    H.side(b, cx + 440, cy + 44, '', '', rows(text, rown), btn)
    for k, (p, t) in enumerate(names):
        TK.rect(b, cx + 440, cy + 43 + 318 * k, 24, 24, PAPER)
        DS.put(b, mark(p, 22, 5 if p else 2), cx + 441, cy + 44 + 318 * k)
        FR.text(b, R, 13, cx + 472, cy + 60 + 318 * k, t, TXT)
    OD.topbar(b, NAME, MENUS)
    return cx, cy


def desk():
    return O.desk_for(NAME, ['files', 'term', 'tictac'])


BTN = (('Ход назад', 'normal'), ('Сдаться', 'normal'))


def cell_a():
    b = desk()
    view(b, lambda b, x, y: small(b, x, y, []), [], 'Против: компьютер (обычный) · 3×3', 'Андрей', 'Компьютер', 'Ваш ход',
         (('Ход назад', 'disabled'), ('Сдаться', 'normal')), ((1, 'нолики — Компьютер'), (0, 'крестики — Андрей')))
    ax, ay, aw, ah = 200, 110, 400, 354
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Новая игра', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    X, Y = ax + 20, ay + 50
    FR.text(b, R, 13, X, Y, 'Соперник', TXT)
    TK.radio(b, X, Y + 12, 'Компьютер', True)
    FR.text(b, R, 13, X + 140, Y + 25, 'уровень', TXT)
    OD.drop(b, X + 200, Y + 9, 150, 'Обычный')
    TK.radio(b, X, Y + 44, 'Человек за этим компьютером', False)
    TK.radio(b, X, Y + 76, 'По сети — пригласить по коду', False)
    TK.radio(b, X, Y + 108, 'По сети — войти по коду друга', False)
    TK.label(b, X + 24, Y + 152, 'Ваше имя в сети:', DIM)
    TK.field(b, X + 140, Y + 136, 210, 'Андрей', 'normal')
    FR.text(b, R, 13, X, Y + 194, 'Правила', TXT)
    OD.drop(b, X + 140, Y + 178, 210, 'Обычные, 3×3')
    FR.text(b, R, 13, X, Y + 234, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 218, 210, 'Крестиками (первый ход)')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    return b


def cell_b():
    b = desk()
    log = [(4, 0), (0, 1), (3, 0), (5, 1)]
    cx, cy = view(b, lambda b, x, y: small(b, x, y, log, ghost=(1, 0)), [sq(q) for q, _ in log],
                  'Против: компьютер (обычный) · 3×3 · ход 3 · крестики', 'Андрей', 'Компьютер', 'Ваш ход', BTN,
                  ((1, 'нолики — Компьютер'), (0, 'крестики — Андрей')))
    G.cursor_at(b, cx + 24 + 20 + 180 + 14, cy + 44 + 20 + 70)
    return b


def cell_c():
    b = desk()
    for seed in range(400):
        g = Nine(seed).play(30)
        if len(g.log) == 30 and len(g.won) >= 3 and len(set(g.won.values())) == 2 and g.next is not None:
            break
    print('nine fields: seed', seed, 'won', g.won, 'next', g.next)
    view(b, lambda b, x, y: nine(b, x, y, g), g.text(), 'Партия K7Q-42M · Петя · девять полей · ход 16 · крестики', 'Андрей', 'Петя',
         'Ваш ход', (('Ничья?', 'normal'), ('Сдаться', 'normal')), ((1, 'нолики — Петя'), (0, 'крестики — Андрей')), title=NAME + ' — Петя',
         net=('ok', 'karabas.uk'), rown=13)
    return b


def cell_d():
    b = desk()
    log = [(4, 0), (3, 1), (5, 0), (8, 1), (0, 0), (1, 1)]
    view(b, lambda b, x, y: small(b, x, y, log, fade=4), [sq(q) for q, _ in log],
         'Вдвоём за этим компьютером · исчезающие · ход 4 · крестики', 'Крестики', 'Нолики', 'Ходят крестики', BTN,
         ((1, 'нолики'), (0, 'крестики')))
    return b


def cell_e():
    b = desk()
    log = [(4, 0), (5, 1), (0, 0), (8, 1), (2, 0), (1, 1), (6, 0)]
    won = three(dict(log), 0)
    cx, cy = view(b, lambda b, x, y: small(b, x, y, log, won=won), [sq(q) for q, _ in log], 'Партия K7Q-42M · Петя · три в ряд',
                  'Андрей', 'Петя', 'Партия окончена', (('Реванш', 'normal'), ('Мои партии', 'normal')),
                  ((1, 'нолики — Петя'), (0, 'крестики — Андрей')), title=NAME + ' — Петя', net=('ok', 'karabas.uk'), turn_me=False, rown=7)
    bx, by = cx + 440, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, 'Вы выиграли!', TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'Три в ряд', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 2 : 1', DIM)
    return b


def icon(n, var='B'):
    """A: two crosses, two noughts; B: a big cross and a nought (chosen); C: 3x3, the slant of crosses won"""
    S = 384
    im4 = Image.new('RGBA', (S, S), PAPER + (255,))
    d = ImageDraw.Draw(im4)

    def put(p, s, cx, cy, v):
        im4.alpha_composite(whole(p, v).resize((s, s), Image.LANCZOS), (int(cx - s / 2), int(cy - s / 2)))
    if var == 'A':
        d.rectangle([187, 0, 197, S], fill=PLINE + (255,))
        d.rectangle([0, 187, S, 197], fill=PLINE + (255,))
        for p, x, y in ((0, 0, 0), (1, 1, 0), (1, 0, 1), (0, 1, 1)):
            put(p, 130, 104 + x * 177, 104 + y * 177, 5 if p == 0 else 4)
    elif var == 'B':
        for k in range(1, 4):
            d.rectangle([k * 96 - 3, 0, k * 96 + 3, S], fill=PLINE + (255,))
            d.rectangle([0, k * 96 - 3, S, k * 96 + 3], fill=PLINE + (255,))
        put(0, 210, 136, 136, 5)
        put(1, 190, 258, 258, 4)
    else:
        for k in (1, 2):
            d.rectangle([k * 128 - 6, 24, k * 128 + 6, S - 24], fill=INK + (255,))
            d.rectangle([24, k * 128 - 6, S - 24, k * 128 + 6], fill=INK + (255,))
        for p, x, y in ((0, 0, 0), (0, 1, 1), (0, 2, 2), (1, 2, 0), (1, 0, 2)):
            put(p, 92, 68 + x * 124, 68 + y * 124, 5 if p == 0 else 4)
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle([S * .04, S * .04, S * .96, S * .96], radius=S * .17, fill=255)
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    im.paste(im4, (0, 0), m)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 70, 40, 660, 510, 'Рисунок и значок', True, ('close',))
    FR.text(b, B, 13, cx + 20, cy + 30, 'Крестики и нолики KDE Bovo: пять разных каждого', TXT)
    TK.rect(b, cx + 20, cy + 46, 620, 232, PAPER)
    for k in range(5):
        for p in (0, 1):
            DS.put(b, mark(p, 104, k + 1), cx + 30 + k * 122, cy + 52 + p * 112)
    y = cy + 302
    FR.text(b, B, 13, cx + 20, y + 60, 'Значок', TXT)
    for i, v in enumerate('ABC'):
        x = cx + 130 + i * 170
        FR.text(b, B, 13, x, y + 60, v, TXT)
        DS.put(b, icon(48, v).resize((96, 96), Image.NEAREST), x + 16, y)
        for n, dx in ((48, 16), (24, 72), (16, 104)):
            DS.put(b, icon(n, v), x + dx, y + 104 + (48 - n) // 2)
    return b


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: icon(n) if kind == 'tictac' else _prev(kind, n)


def main():
    OD.sheet('О21.9: «Крестики-нолики» (800×600, 1:1)',
             [('A: «Новая игра»: правила — обычные, исчезающие или девять полей', cell_a()),
              ('B: обычные 3×3: ход — щелчок, под указателем виден свой знак', cell_b()),
              ('C: по сети, «Девять полей»: зелёное — поле, куда нужно ходить', cell_c()),
              ('D: вдвоём, «Исчезающие»: бледный крестик пропадёт после хода', cell_d()),
              ('E: конец партии: три отмечены', cell_e()),
              ('F: рисунок и значок: A, B или C', cell_f())],
             [
              'Обычные (по умолчанию): три своих в ряд на поле 3×3; поле заполнено — ничья.',
              'Исчезающие: на поле не больше трёх своих; четвёртый знак стирает самый старый. 100 ходов без победы — ничья.',
              'Девять полей: клетка хода указывает поле ответа (левая верхняя — левое верхнее). Занять поле — три в ряд на нём,',
              'выиграть — три поля в ряд. Указанное поле занято или заполнено — ходить можно в любое другое; ходов нет — ничья.',
              'Крестики ходят первыми, в реванше стороны меняются. Сеть, ничья, ход назад и рекорды — как в «Шашках».'],
             'o21-tictac.png')



def emit():
    """the program's pictures, committed: icon.png, the About box's ttpics.h, the marks for tools/mkttset.py"""
    app = os.path.join(M.PIECES, '..', '..', 'tictac')
    im = icon(48)
    im.save(os.path.join(app, 'icon.png'))
    out = ['/* generated by docs/sketches/o21_tictac.py --emit (the approved sketch o21-tictac.png): do not edit. ARGB4444. */']
    out += O.c_table('icon48', im, 'the icon: a cross and a nought (KDE Bovo)')
    open(os.path.join(app, 'ttpics.h'), 'w').write('\n'.join(out) + '\n')
    im = Image.new('RGBA', (520, 600), (0, 0, 0, 0))
    for p in (0, 1):
        for v in range(5):
            im.paste(mark(p, 104, v + 1), (v * 104, p * 104))           # crosses, noughts; those that go next
            im.paste(mark(p, 104, v + 1, 30), (v * 104, 208 + p * 104))
            im.paste(mark(p, 36, v + 1), ((p * 5 + v) * 36, 528))       # the nine fields'; those of a closed one
            im.paste(mark(p, 36, v + 1, 25), ((p * 5 + v) * 36, 564))
        im.paste(mark(p, 104, 1, 45), (p * 104, 416))                   # under the pointer
        im.paste(mark(p, 36, 1, 45), (360 + p * 36, 528))
        im.paste(mark(p, 112, 4 if p else 5), (208 + p * 112, 416))     # a field's
        im.paste(mark(p, 22, 5 if p else 2), (432 + p * 22, 416))       # the panel's
    im.save(os.path.join(app, 'marks.png'), optimize=True)


if __name__ == '__main__':
    emit() if sys.argv[1:] == ['--emit'] else main()
