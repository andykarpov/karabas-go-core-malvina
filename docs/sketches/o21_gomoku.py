#!/usr/bin/env python3
"""О21.7 sketch for approval: «Гомоку» in the look of o21_checkers.py, with ready stones (sdk/apps/gomoku/pieces):
    o21-gomoku.png  A: «Новая игра» with the rules; B: against the computer; C: renju over the net, the points forbidden to
                    black; D: two here, noughts and crosses on squared paper; E: the end, five marked; F: the sets, the icon
    python3 docs/sketches/o21_gomoku.py  ->  docs/sketches/o21-gomoku.png
The positions are played here by a small player, so every frame is a possible one."""
import io
import os
import subprocess
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_checkers as K    # noqa: E402
from o21_checkers import H, O, G, OD, FR, TK, DK, DS, R, B, TXT, PAGE, LINE, WHITE, DIM, MENUS, ctext  # noqa: E402

PIECES = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'gomoku', 'pieces')     # as published; README.md there
SETS = (('kigo', 'Камни'), ('shudan', 'Плоские камни'), ('scribble', 'Крестики-нолики'))
WOOD, WLINE = (222, 176, 104), (112, 78, 40)
PAPER, PLINE = (252, 252, 248), (176, 200, 228)
GREEN, BAD = (40, 150, 70), (206, 46, 40)
N, C = 15, 26
raw, cache = {}, {}


def render(st, p, v=1):
    """p: 0 black (crosses), 1 white (noughts); v: the hand-drawn set has five of each"""
    if (st, p, v) not in raw:
        f, i = {'kigo': ('kigo_plain.svg', ('black_stone', 'white_stone')[p]), 'shudan': (('stone_1.svg', 'stone_-1.svg')[p], None),
                'scribble': ('theme.svg', 'xo'[p] + str(v))}[st]
        a = ['rsvg-convert', '-w', '512', '-h', '512', '-a'] + (['--export-id', i] if i else []) + [os.path.join(PIECES, st, f)]
        q = Image.open(io.BytesIO(subprocess.run(a, check=True, stdout=subprocess.PIPE).stdout)).convert('RGBA')
        if st == 'kigo':                    # its frame is wide: the stone and a little of its shadow
            q = q.crop((72, 78, 476, 482))
        raw[st, p, v] = q
    return raw[st, p, v]


def stone(p, n, st='kigo', v=1, ghost=False):
    if (p, n, st, v, ghost) not in cache:
        m = n if st == 'kigo' else n - 2 if st == 'shudan' else n - 6
        q = render(st, p, v).resize((m, m), Image.LANCZOS)
        im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
        im.alpha_composite(q, ((n - m) // 2, (n - m) // 2))
        if ghost:
            im.putalpha(im.getchannel('A').point(lambda a: a // 2))
        cache[p, n, st, v, ghost] = DS.to4444(im)
    return cache[p, n, st, v, ghost]


D4 = ((1, 0), (0, 1), (1, 1), (1, -1))


class Game:
    def __init__(self, *opening):
        self.at, self.log = {}, []
        for m in opening:
            self.put(('abcdefghijklmno'.index(m[0]), int(m[1:]) - 1))

    def put(self, q):
        self.at[q] = len(self.log) % 2
        self.log.append(q)

    def run(self, q, d, p):
        n, ends = 1, 0
        for s in (1, -1):
            k = 1
            while self.at.get((q[0] + s * k * d[0], q[1] + s * k * d[1])) == p:
                n, k = n + 1, k + 1
            e = (q[0] + s * k * d[0], q[1] + s * k * d[1])
            ends += e not in self.at and 0 <= e[0] < N and 0 <= e[1] < N
        return n, ends

    def worth(self, q, p):
        s = 0
        for d in D4:
            n, e = self.run(q, d, p)
            s += 100000 if n >= 5 else 0 if not e else {1: 2, 2: 12, 3: 90, 4: 4000}[n] * (4 if e == 2 else 1)
        return s

    def play(self, n, blunder=()):
        for _ in range(n):
            if self.five():
                break
            p = len(self.log) % 2
            near = {(f + x, r + y) for f, r in self.at for x in (-2, -1, 0, 1, 2) for y in (-2, -1, 0, 1, 2)}
            w = .3 if len(self.log) in blunder else .9
            self.put(max((self.worth(q, p) + w * self.worth(q, 1 - p) - .1 * (abs(q[0] - 7) + abs(q[1] - 7)), q) for q in sorted(near)
                         if q not in self.at and 0 <= q[0] < N and 0 <= q[1] < N)[1])
        return self

    def five(self):
        for q, p in self.at.items():
            for d in D4:
                row = [(q[0] + k * d[0], q[1] + k * d[1]) for k in range(5)]
                if all(self.at.get(s) == p for s in row):
                    return row
        return []

    def open3(self, q, d):              # black's open three made there (simply: three in a row, both ends free, room for five)
        n, e = self.run(q, d, 0)
        return n == 3 and e == 2

    def banned(self):                   # renju: two threes, two fours, six
        out = []
        for f in range(N):
            for r in range(N):
                q = (f, r)
                if q in self.at or any(self.run(q, d, 0)[0] == 5 for d in D4):
                    continue
                if any(self.run(q, d, 0)[0] > 5 for d in D4) or sum(self.open3(q, d) for d in D4) > 1 or \
                        sum(self.run(q, d, 0)[0] == 4 and self.run(q, d, 0)[1] > 0 for d in D4) > 1:
                    out.append(q)
        return out

    def rows(self, n=14):
        t = [name(q) for q in self.log]
        return [(i // 2 + 1, t[i], t[i + 1] if i + 1 < len(t) else '') for i in range(0, len(t), 2)][-n:]


def name(q):
    return 'abcdefghijklmno'[q[0]] + str(q[1] + 1)


def board(b, x, y, g, st='kigo', ghost=None, banned=(), five=()):
    paper = st == 'scribble'
    TK.rect(b, x, y, 400, 400, PAPER if paper else WOOD)
    TK.frame(b, x - 1, y - 1, 402, 402, (70, 54, 40), cut=False)
    ox, oy = x + 18, y + 18
    if paper:                               # in the squares, as on paper
        for k in range(N + 1):
            TK.rect(b, ox - 13 + k * C, oy - 13, 1, N * C + 1, PLINE)
            TK.rect(b, ox - 13, oy - 13 + k * C, N * C + 1, 1, PLINE)
    else:                                   # on the crossings
        for k in range(N):
            TK.rect(b, ox + k * C, oy, 1, 14 * C + 1, WLINE)
            TK.rect(b, ox, oy + k * C, 14 * C + 1, 1, WLINE)
        for f, r in ((3, 3), (11, 3), (7, 7), (3, 11), (11, 11)):
            TK.rect(b, ox + f * C - 2, oy + r * C - 2, 5, 5, WLINE)
    at = lambda q: (ox + q[0] * C, oy + (14 - q[1]) * C)        # noqa: E731
    for q in five:
        px, py = at(q)
        TK.rect(b, px - 12, py - 12, 25, 25, (150, 206, 120))
    for q, p in g.at.items():
        px, py = at(q)
        DS.put(b, stone(p, C, st, (q[0] * 7 + q[1] * 3) % 5 + 1), px - 12, py - 12)
    if g.log and not five:
        px, py = at(g.log[-1])
        if paper:
            TK.frame(b, px - 12, py - 12, 25, 25, (214, 160, 40), cut=False)
            TK.frame(b, px - 11, py - 11, 23, 23, (214, 160, 40), cut=False)
        else:
            TK.rect(b, px - 4, py - 4, 7, 7, BAD)
    for q in banned:
        px, py = at(q)
        for k in range(-4, 5):
            TK.rect(b, px + k, py + k, 2, 2, BAD)
            TK.rect(b, px + k, py - k, 2, 2, BAD)
    if ghost:
        px, py = at(ghost)
        DS.put(b, stone(len(g.log) % 2, C, st, 1, True), px - 12, py - 12)
    for k in range(N):
        ctext(b, R, 12, ox + k * C, y + 415, 'abcdefghijklmno'[k], DIM)
        ctext(b, R, 12, x - 11, oy + k * C + 4, str(15 - k), DIM)


def who(b, x, y, p, t, st):
    if st == 'scribble':
        TK.rect(b, x, y - 1, 24, 24, PAPER)
    else:
        TK.rect(b, x, y - 1, 24, 24, WOOD)
    DS.put(b, stone(p, 22, st, 5 if p else 2), x + 1, y)
    FR.text(b, R, 13, x + 32, y + 16, t, TXT)


def view(b, g, status, me, opp, state, btn, names, st='kigo', title='Гомоку', offer=None, rows=14, **kw):
    brd = {k: kw.pop(k) for k in ('ghost', 'banned', 'five') if k in kw}
    cx, cy, cw, ch = H.chess_win(b, status, me, opp, state, title, **kw)
    board(b, cx + 24, cy + 44, g, st, **brd)
    H.side(b, cx + 440, cy + 44, '', '', g.rows(rows), btn, **({'offer': offer} if offer else {}))
    for k, (p, t) in enumerate(names):
        who(b, cx + 440, cy + 44 + 318 * k, p, t, st)
    OD.topbar(b, 'Гомоку', MENUS)
    return cx, cy


def desk():
    return O.desk_for('Гомоку', ['files', 'term', 'gomoku'])


BTN = (('Ход назад', 'normal'), ('Сдаться', 'normal'))


def cell_a():
    b = desk()
    view(b, Game(), 'Против: компьютер (обычный) · пять и больше', 'Андрей', 'Компьютер', 'Ваш ход', (('Ход назад', 'disabled'), ('Сдаться', 'normal')),
         ((1, 'белые — Компьютер'), (0, 'чёрные — Андрей')))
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
    OD.drop(b, X + 140, Y + 178, 210, 'Пять и больше')
    FR.text(b, R, 13, X, Y + 234, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 218, 210, 'Чёрными (первый ход)')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    return b


def cell_b():
    b = desk()
    g = Game('h8', 'i9', 'i7', 'g9').play(14)
    gh = (9, 10)
    while gh in g.at:
        gh = (gh[0] + 1, gh[1])
    cx, cy = view(b, g, 'Против: компьютер (обычный) · пять и больше · ход 10 · чёрные', 'Андрей', 'Компьютер', 'Ваш ход', BTN,
                  ((1, 'белые — Компьютер'), (0, 'чёрные — Андрей')), ghost=gh)
    G.cursor_at(b, cx + 24 + 18 + gh[0] * C + 3, cy + 44 + 18 + (14 - gh[1]) * C + 3)
    return b


def cell_c():
    b = desk()
    g = Game('h8', 'h9', 'i8', 'g7', 'j9', 'k10', 'j10', 'f9', 'g6', 'e5', 'f6', 'l7')
    print('forbidden:', [name(q) for q in g.banned()])
    view(b, g, 'Партия K7Q-42M · Петя · рэндзю · ход 7 · чёрные', 'Андрей', 'Петя', 'Ваш ход', (('Ничья?', 'disabled'), ('Сдаться', 'normal')),
         ((1, 'белые — Петя'), (0, 'чёрные — Андрей')), title='Гомоку — Петя', net=('ok', 'karabas.uk'), offer='Петя предлагает ничью', banned=g.banned())
    return b


def cell_d():
    b = desk()
    g = Game('h8', 'g9', 'h10', 'h9').play(17)
    view(b, g, 'Вдвоём за этим компьютером · ровно пять · ход 11 · нолики', 'Крестики', 'Нолики', 'Ходят нолики', BTN,
         ((1, 'нолики'), (0, 'крестики')), st='scribble', turn_me=False)
    return b


def cell_e():
    b = desk()
    g = Game('h8', 'i8', 'i9', 'g7').play(80, blunder=(13, 15, 17, 19, 21))
    f = g.five()
    print('the end:', len(g.log), [name(q) for q in f])
    won = f and g.at[f[0]] == 0
    cx, cy = view(b, g, 'Партия K7Q-42M · Петя · пять в ряд', 'Андрей', 'Петя', 'Партия окончена', (('Реванш', 'normal'), ('Мои партии', 'normal')),
                  ((1, 'белые — Петя'), (0, 'чёрные — Андрей')), title='Гомоку — Петя', net=('ok', 'karabas.uk'), five=f, turn_me=False, rows=7)
    bx, by = cx + 440, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, 'Вы выиграли!' if won else 'Вы проиграли', TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'Пять в ряд', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 2 : 1', DIM)
    return b


def icon(n, var='B'):
    """the ready stones. A: five on the slant are won: three seen; B: one black, one white on a crossing; C: a cross, a nought"""
    M = 384
    im4 = Image.new('RGBA', (M, M), (PAPER if var == 'C' else WOOD) + (255,))
    d = ImageDraw.Draw(im4)
    for k in range(1, 4) if var != 'B' else (1, 2):
        p = M * k // (4 if var != 'B' else 3)
        if var == 'C':
            continue
        d.rectangle([p - 5, 0, p + 5, M], fill=WLINE + (255,))
        d.rectangle([0, p - 5, M, p + 5], fill=WLINE + (255,))
    if var == 'C':
        d.rectangle([M // 2 - 5, 0, M // 2 + 5, M], fill=PLINE + (255,))
        d.rectangle([0, M // 2 - 5, M, M // 2 + 5], fill=PLINE + (255,))

    def put(st, p, s, cx, cy, v=1):
        q = render(st, p, v)
        q = q.resize((s, s), Image.LANCZOS)
        im4.alpha_composite(q, (int(cx - s / 2), int(cy - s / 2)))
    if var == 'A':
        for p, f, r in ((0, 1, 3), (0, 2, 2), (0, 3, 1), (1, 1, 1), (1, 3, 3)):
            put('kigo', p, 100, M * f / 4, M * r / 4)
    elif var == 'B':
        put('kigo', 0, 176, M / 3, M * 2 / 3 - 4)
        put('kigo', 1, 176, M * 2 / 3, M / 3)
    else:
        put('scribble', 0, 130, M * .27, M * .27, 5)
        put('scribble', 1, 130, M * .73, M * .27, 4)
        put('scribble', 1, 130, M * .27, M * .73, 4)
        put('scribble', 0, 130, M * .73, M * .73, 5)
    m = Image.new('L', (M, M), 0)
    ImageDraw.Draw(m).rounded_rectangle([M * .04, M * .04, M * .96, M * .96], radius=M * .17, fill=255)
    im = Image.new('RGBA', (M, M), (0, 0, 0, 0))
    im.paste(im4, (0, 0), m)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 70, 40, 660, 510, 'Наборы и значок', True, ('close',))
    for k, (st, t) in enumerate(SETS):
        y = cy + 12 + k * 94
        FR.text(b, B, 13, cx + 20, y + 46, t, TXT)
        x = cx + 150
        TK.rect(b, x, y, 9 * C, 3 * C + 4, PAPER if st == 'scribble' else WOOD)
        for j in range(10 if st == 'scribble' else 9):
            TK.rect(b, x + j * C + (0 if st == 'scribble' else 13), y, 1, 3 * C + 4, PLINE if st == 'scribble' else WLINE)
        for j in range(4 if st == 'scribble' else 3):
            TK.rect(b, x, y + 2 + j * C + (0 if st == 'scribble' else 13), 9 * C, 1, PLINE if st == 'scribble' else WLINE)
        for j in range(27):
            if j % 4 != 3:
                DS.put(b, stone(j % 3 % 2, C, st, j % 5 + 1), x + j % 9 * C, y + 2 + j // 9 * C)
        for p in (0, 1):
            TK.rect(b, cx + 420 + p * 100, y, 82, 82, PAPER if st == 'scribble' else WOOD)
            DS.put(b, stone(p, 78, st, 5 if p == 0 else 4), cx + 422 + p * 100, y + 2)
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
OD.prog_icon = lambda kind, n: icon(n) if kind == 'gomoku' else _prev(kind, n)


def main():
    OD.sheet('О21.7: «Гомоку» (800×600, 1:1)',
             [('A: «Новая игра»: правила — пять и больше, ровно пять или рэндзю', cell_a()),
              ('B: ход — щелчок; под указателем виден свой камень, последний ход — с красной меткой', cell_b()),
              ('C: по сети, рэндзю: красным — точки, куда чёрным ходить нельзя', cell_c()),
              ('D: вдвоём, набор «Крестики-нолики»: в клетках бумаги', cell_d()),
              ('E: конец партии: пять отмечены', cell_e()),
              ('F: три готовых набора и значок: A, B или C', cell_f())],
             [
              'Доска 15×15, чёрные ходят первыми. Цель — пять своих подряд: по горизонтали, вертикали или наискосок.',
              'Пять и больше (по умолчанию): шесть подряд — тоже победа. Ровно пять: шесть и больше не считаются.',
              'Рэндзю: чёрным нельзя ставить две открытые тройки, две четвёрки и шесть подряд; у белых запретов нет и шесть — победа.',
              'Доска заполнена — ничья. Запись: h8, i9; сеть, ничья, реванш, ход назад и рекорды — как в «Шашках».'],
             'o21-gomoku.png')


def emit():
    """the program's pictures, committed: icon.png, the About box's gmpics.h, the sets' rows for tools/mkgmset.py"""
    app = os.path.join(PIECES, '..')
    im = icon(48)
    im.save(os.path.join(app, 'icon.png'))
    out = ['/* generated by docs/sketches/o21_gomoku.py --emit (the approved sketch o21-gomoku.png): do not edit. ARGB4444. */']
    out += O.c_table('icon48', im, 'the icon: a black stone, a white one (Kigo)')
    open(os.path.join(app, 'gmpics.h'), 'w').write('\n'.join(out) + '\n')
    for st, _ in SETS:                      # 5 black, 5 white, black and white half seen; under them the small two
        row = Image.new('RGBA', (12 * C, C + 22), (0, 0, 0, 0))
        for k in range(10):
            row.paste(stone(k // 5, C, st, k % 5 + 1), (k * C, 0))
        for p in (0, 1):
            row.paste(stone(p, C, st, 1, True), ((10 + p) * C, 0))
            row.paste(stone(p, 22, st, 5 if p else 2), (p * 22, C))
        row.save(os.path.join(PIECES, st + '.png'))


if __name__ == '__main__':
    emit() if sys.argv[1:] == ['--emit'] else main()
