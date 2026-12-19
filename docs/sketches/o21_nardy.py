#!/usr/bin/env python3
"""О21.8 sketch for approval: «Длинные нарды», ready boards, pieces and dice (sdk/apps/nardy/pieces):
    o21-nardy.png  A: «Новая игра»; B: against the computer, a piece picked, its points marked; C: over the net, the other's
                   throw; D: two here, bearing off, the wooden set; E: the end, a mars, the modern set; F: the sets, the icon
    python3 docs/sketches/o21_nardy.py  ->  docs/sketches/o21-nardy.png
The positions are played here by the rules, so every frame is a possible one."""
import io
import os
import random
import subprocess
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_checkers as K    # noqa: E402
from o21_checkers import O, G, OD, FR, TK, DK, DS, R, B, TXT, PAGE, LINE, WHITE, DIM, MENUS, ctext  # noqa: E402

PIECES = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'nardy', 'pieces')      # as published; README.md there
SETS = (('classic', 'Классические'), ('wooden', 'Деревянные'), ('contemporary', 'Современные'))
BW, BH, S, SD = 520, 400, 32, 34       # the board, a piece, a die
GREEN = (40, 150, 70)
DICE = ('one', 'two', 'three', 'four', 'five', 'six')
cache = {}


def svg(st, n, w, h):
    if (st, n, w, h) not in cache:
        f = os.path.join(PIECES, 'classic' if n == 'board' and st == 'wooden' else st, n + '.svg')
        p = subprocess.run(['rsvg-convert', '-w', str(w * 3), '-h', str(h * 3), f], check=True, stdout=subprocess.PIPE).stdout
        cache[st, n, w, h] = Image.open(io.BytesIO(p)).convert('RGBA').resize((w, h), Image.LANCZOS)
    return cache[st, n, w, h]


def pic(st, n, w, faint=False):
    q = svg(st, n, w, w)
    if n in 'wb':                           # the piece's frame is wide
        q = svg(st, n, 4 * w, 4 * w)
        q = q.crop(q.getbbox())
        if n == 'w' and w <= 22:            # a small white piece lies on white: a thin grey rim
            r = Image.new('RGBA', (8 * w, 8 * w), (0, 0, 0, 0))
            ImageDraw.Draw(r).ellipse((0, 0, 8 * w - 1, 8 * w - 1), fill=(120, 124, 132, 255))
            r = r.resize((w, w), Image.LANCZOS)
            r.alpha_composite(q.resize((w - 2, w - 2), Image.LANCZOS), (1, 1))
            q = r
        q = q.resize((w, w), Image.LANCZOS)
    if faint:
        q = q.copy()
        q.putalpha(q.getchannel('A').point(lambda a: a * 2 // 5))
    return DS.to4444(q)


class Game:
    """points by their owner's numbers: 24 the head, 1 .. 6 home, 0 off; the other's point p is mine (p + 11) % 24 + 1"""
    def __init__(self, seed):
        self.rnd = random.Random(seed)
        self.n = [{24: 15}, {24: 15}]
        self.side, self.log, self.dice = 0, [], None

    def at(self, c, p):
        return self.n[c].get(p, 0)

    def legal(self, p, d, head):
        c = self.side
        if not self.at(c, p) or (p == 24 and not head):
            return False
        t = p - d
        if t > 0:
            if self.at(c ^ 1, (t + 11) % 24 + 1):
                return False
            m = {q for q, k in self.n[c].items() if k} | {t}         # six in a row only with one of the other's before them
            if self.at(c, p) == 1:
                m.discard(p)
            for lo in range(1, 20):
                if all(q in m for q in range(lo, lo + 6)):
                    if not any(k and (q + 11) % 24 + 1 < lo for q, k in self.n[c ^ 1].items()):
                        return False
            return True
        far = max(q for q, k in self.n[c].items() if k)
        return far <= 6 and (t == 0 or p == far)

    def move(self, p, d):
        c = self.side
        self.n[c][p] -= 1
        t = max(0, p - d)
        self.n[c][t] = self.n[c].get(t, 0) + 1
        return (p, t)

    def throw(self):
        self.dice = (self.rnd.randint(1, 6), self.rnd.randint(1, 6))

    def turn(self):
        self.throw()
        a, b = self.dice
        left, head, made = [a] * 4 if a == b else [max(a, b), min(a, b)], 1, []
        if len(self.log) < 2 and a == b and a in (3, 4, 6):
            head = 2
        go = True
        while left and go:
            go = False
            for d in list(left):
                c = [p for p in range(24, 0, -1) if self.legal(p, d, head)]
                if c:
                    p = 24 if 24 in c else self.rnd.choice(c[:3])
                    head -= p == 24
                    made.append(self.move(p, d))
                    left.remove(d)
                    go = True
                    break
        self.log.append((self.side, (a, b), made))
        self.side ^= 1

    def over(self):
        return any(self.at(c, 0) == 15 for c in (0, 1))


def moves_text(made):
    out = []
    for p, t in made:                       # one piece's steps together
        for k, (a, z) in enumerate(out):
            if z == p:
                out[k] = (a, t)
                break
        else:
            out.append((p, t))
    return ' '.join('%d/%s' % (a, z or 'сб.') for a, z in out) if out else 'хода нет'


def spot(p):                                # the column's middle, top or bottom, of white's point p
    k = p - 13 if p > 12 else 12 - p        # columns from the left
    x = (42.6 + 42.7 * (k + .5) if k < 6 else 341 + 42.7 * (k - 5.5)) * BW / 640
    return round(x), p > 12


def put(b, st, c, x, y, w=S, faint=False):
    DS.put(b, pic(st, 'wb'[c], w, faint), x, y)


def board(b, x, y, g, st='classic', dice=None, sel=None, go=(), nums=0):
    DS.put(b, DS.to4444(svg(st, 'board', BW, BH)), x, y)
    TK.frame(b, x - 1, y - 1, BW + 2, BH + 2, (70, 54, 40), cut=False)
    ink = (90, 100, 90) if st == 'contemporary' else (240, 226, 200)
    y0, y1 = y + 27, y + BH - 27
    for p in range(1, 25):
        px, top = spot(p)
        ctext(b, R, 12, x + px, y + (18 if top else BH - 9), str(p if not nums else (p + 11) % 24 + 1), ink)
        for c in (0, 1):
            n = g.at(c, p if not c else (p + 11) % 24 + 1)
            if not n:
                continue
            step = min(S - 3, (150 - S) / max(1, n - 1))
            for k in range(n):
                yy = y0 + k * step if top else y1 - S - k * step
                if sel == (c, p) and k == n - 1:
                    TK.rect(b, x + px - 18, int(yy) - 2, 36, 36, (126, 168, 92))
                put(b, st, c, x + px - S // 2, int(yy))
            if n > 5:
                yy = y0 + (n - 1) * step if top else y1 - S - (n - 1) * step
                ctext(b, B, 13, x + px, int(yy) + 21, str(n), (40, 40, 40) if not c or st == 'contemporary' and not c else (240, 240, 236))
    for p in go:
        px, top = spot(p)
        n = g.at(0, p) + g.at(1, (p + 11) % 24 + 1)
        step = min(S - 3, (150 - S) / max(1, n))
        yy = y0 + n * step if top else y1 - S - n * step
        put(b, st, sel[0], x + px - S // 2, int(yy), faint=True)
        TK.rect(b, x + px - 4, int(yy) + 12, 9, 9, GREEN)
    for k, (c, v, used) in enumerate(dice or ()):
        DS.put(b, pic(st, 'wb'[c] + 'dice' + DICE[v - 1], SD, used), x + (385 if not c else 122) - (len(dice) * 42 - 8) // 2 + k * 42, y + BH // 2 - SD // 2)


def side(b, x, y, g, names, off, btn, st='classic', rows=14, hot=True, skip=0):
    w = 206
    for k, (c, t) in enumerate(names):
        yy = y if k == 0 else y + 318
        put(b, st, c, x + 1, yy, 22)
        FR.text(b, R, 13, x + 32, yy + 16, t, TXT)
        FR.text(b, B, 13, x + w - 6 - FR.width(B, 13, off[k]), yy + 16, off[k], TXT)
    ly, lh = y + 28, 284
    TK.rect(b, x, ly, w, lh, WHITE)
    TK.frame(b, x, ly, w, lh, LINE, cut=False)
    log = g.log[:len(g.log) - skip]
    for k, (c, d, made) in enumerate(log[-rows:]):
        yy = ly + 4 + 20 * k
        if k == len(log[-rows:]) - 1 and hot:
            TK.rect(b, x + 1, yy, w - 2, 19, (220, 232, 250))
        put(b, st, c, x + 8, yy + 3, 13)
        FR.text(b, B, 13, x + 28, yy + 14, '%d-%d' % d, TXT)
        FR.text(b, R, 13, x + 60, yy + 14, moves_text(made), TXT)
    for k, (t, s) in enumerate(btn):
        TK.button(b, x + k * 106, y + 354, 100, t, s if s != 'default' else 'normal', False, default=s == 'default')


def view(b, g, status, me, opp, state, names, off, btn, title='Длинные нарды', net=None, turn_me=True, st='classic', rows=14, hot=True, skip=0, **kw):
    cx, cy, cw, ch = OD.win(b, 10, 30, 780, 514, title, True, ('min', 'close'))
    OD.status(b, cx, cy + ch - 24, cw, status)
    O.who_bar(b, cx, cy, cw, me, opp, state, net=net, turn_me=turn_me)
    board(b, cx + 18, cy + 52, g, st, **kw)
    side(b, cx + 554, cy + 44, g, names, off, btn, st, rows, hot, skip)
    OD.topbar(b, 'Длинные нарды', MENUS)
    return cx, cy


def desk():
    return O.desk_for('Длинные нарды', ['files', 'term', 'nardy'])


def play(seed, n):
    g = Game(seed)
    for _ in range(n):
        g.turn()
    return g


def cell_a():
    b = desk()
    view(b, Game(1), 'Против: компьютер (обычный) · ход 1 · белые', 'Андрей', 'Компьютер', 'Ваш ход', ((1, 'Компьютер'), (0, 'Андрей')), ('0', '0'),
         (('Отменить', 'disabled'), ('Бросить', 'default')))
    ax, ay, aw, ah = 200, 110, 400, 314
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
    FR.text(b, R, 13, X, Y + 194, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 178, 210, 'Белыми (первый ход)')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    return b


def cell_b():
    b = desk()
    g = play(5, 18)
    g.throw()
    a, z = g.dice
    c = [(p, [p - d for d in (a, z) if g.legal(p, d, 1) and p > d]) for p in range(23, 0, -1)]
    p, go = max(c, key=lambda t: (len(t[1]), t[0]))
    cx, cy = view(b, g, 'Против: компьютер (обычный) · ход 10 · белые · бросок %d-%d' % (a, z), 'Андрей', 'Компьютер', 'Ваш ход',
                  ((1, 'Компьютер'), (0, 'Андрей')), ('0', '0'), (('Отменить', 'disabled'), ('Готово', 'disabled')), dice=((0, a, False), (0, z, False)), sel=(0, p), go=go)
    px, top = spot(go[0])
    G.cursor_at(b, cx + 18 + px + 4, cy + 52 + (60 if top else BH - 50))
    return b


def cell_c():
    b = desk()
    g = play(11, 31)
    s, (a, z), made = g.log[-1]
    view(b, g, 'Партия K7Q-42M · Петя · ход 16 · чёрные', 'Андрей', 'Петя', 'Ход соперника', ((1, 'Петя'), (0, 'Андрей')), ('0', '0'),
         (('Отменить', 'disabled'), ('Бросить', 'disabled')), title='Длинные нарды — Петя', net=('ok', 'karabas.uk'), turn_me=False,
         dice=((0, a, True), (0, z, True)))
    return b


def late(seed, test):
    g = Game(seed)
    while not g.over() and not test(g):
        g.turn()
    return g


def cell_d():
    b = desk()
    for seed in range(1, 4000):
        g = late(seed, lambda g: g.side == 1 and g.at(0, 0) >= 4 and g.at(1, 0) >= 3)
        if not g.over():
            break
    n = len(g.log)
    print('bearing off: seed', seed, 'off', g.at(0, 0), g.at(1, 0))
    g.throw()
    a, z = g.dice
    view(b, g, 'Вдвоём за этим компьютером · ход %d · чёрные · бросок %d-%d' % (n // 2 + 1, a, z), 'Белые', 'Чёрные', 'Ходят чёрные', ((1, 'Чёрные'), (0, 'Белые')),
         ('%d' % g.at(1, 0), '%d' % g.at(0, 0)), (('Отменить', 'disabled'), ('Готово', 'disabled')), st='wooden', turn_me=False, dice=((1, a, False), (1, z, False)))
    return b


def cell_e():
    for seed in range(1, 4000):
        g = late(seed, lambda g: False)
        if g.at(0, 0) == 15 and not g.at(1, 0):
            break
    print('the end: seed', seed, 'turns', len(g.log), 'off', g.at(0, 0), g.at(1, 0))
    b = desk()
    cx, cy = view(b, g, 'Партия K7Q-42M · Петя · Марс', 'Андрей', 'Петя', 'Партия окончена', ((1, 'Петя'), (0, 'Андрей')), ('0', '15'),
                  (('Реванш', 'normal'), ('Мои партии', 'normal')), title='Длинные нарды — Петя', net=('ok', 'karabas.uk'), turn_me=False, st='contemporary', rows=7)
    bx, by = cx + 554, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, 'Вы выиграли!', TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'Марс: 2 очка', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 4 : 1', DIM)
    return b


def icon(n, var='C'):
    """A: a die of each colour; B: the board's points, a white piece, a black one; C: the points, a piece, a die"""
    M = 384
    im = Image.new('RGBA', (M, M), (0, 0, 0, 0))
    bd = svg('classic', 'board', 900, 900)
    im4 = bd.crop((60, 60, 60 + 240, 60 + 240)).resize((M, M), Image.LANCZOS) if var != 'A' else bd.crop((70, 400, 190, 520)).resize((M, M), Image.LANCZOS)
    im4 = im4.convert('RGBA')

    def one(name, s, x, y):
        q = svg('classic', name, s, s)
        if name in 'wb':
            q = svg('classic', name, 600, 600)
            q = q.crop(q.getbbox()).resize((s, s), Image.LANCZOS)
        im4.alpha_composite(q, (x, y))
    if var == 'A':
        one('wdicefive', 180, 40, 36)
        one('bdicesix', 180, 164, 168)
    elif var == 'B':
        one('w', 176, 30, 24)
        one('b', 176, 176, 184)
    else:
        one('w', 190, 24, 22)
        one('wdicefive', 180, 178, 178)
    m = Image.new('L', (M, M), 0)
    ImageDraw.Draw(m).rounded_rectangle([M * .04, M * .04, M * .96, M * .96], radius=M * .17, fill=255)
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
        TK.rect(b, x, y, 480, 82, PAGE)
        DS.put(b, DS.to4444(svg(st, 'board', BW, BH).crop((20, 300, 500, 382))), x, y)
        for j in range(8):
            put(b, st, j % 2, x + 15 + j * 34, y + 40)
        for j in range(6):
            DS.put(b, pic(st, 'wb'[j % 2] + 'dice' + DICE[j], SD), x + 250 + 18 + j * 35, y + 4)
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
OD.prog_icon = lambda kind, n: icon(n) if kind == 'nardy' else _prev(kind, n)


def main():
    OD.sheet('О21.8: «Длинные нарды» (800×600, 1:1)',
             [('A: «Новая игра»; на доске — начало: все 15 шашек на «голове»', cell_a()),
              ('B: ход: шашка выбрана, видно, куда она пойдёт каждой костью', cell_b()),
              ('C: по сети: кости бросает сервер, ход соперника', cell_c()),
              ('D: вдвоём, набор «Деревянные»: шашки сбрасывают с доски', cell_d()),
              ('E: конец партии: марс — 2 очка; набор «Современные»', cell_e()),
              ('F: три готовых набора и значок: A, B или C', cell_f())],
             [
              'Все идут против часовой стрелки из «головы» (24) в дом (1–6). На пункт с чужой шашкой встать нельзя, никого не бьют.',
              'С головы — одна шашка за ход; в первом ходу при 3-3, 4-4 и 6-6 — две. Дубль — четыре хода. Ходить обязательно, если можно.',
              'Шесть пунктов подряд занять нельзя, пока впереди них нет ни одной шашки соперника. Все 15 дома — их сбрасывают.',
              'Первый, кто сбросил все, выиграл; соперник не сбросил ни одной — марс, 2 очка. Ничьих нет; ход отменяют до «Готово».'],
             'o21-nardy.png')


def emit():
    """the program's pictures, committed: icon.png, the About box's ndpics.h, the sets for tools/mkndset.py"""
    app = os.path.join(PIECES, '..')
    im = icon(48)
    im.save(os.path.join(app, 'icon.png'))
    out = ['/* generated by docs/sketches/o21_nardy.py --emit (the approved sketch o21-nardy.png): do not edit. ARGB4444. */']
    out += O.c_table('icon48', im, 'the icon: the points, a piece, a die (PlayStrategy)')
    open(os.path.join(app, 'ndpics.h'), 'w').write('\n'.join(out) + '\n')
    for st, _ in SETS:
        im = Image.new('RGBA', (444, 100) if st == 'wooden' else (520, 500), (0, 0, 0, 0))
        for c in (0, 1):
            for k in range(2):
                im.paste(pic(st, 'wb'[c], S, k == 1), ((k * 2 + c) * S, 0))
            im.paste(pic(st, 'wb'[c], 22), (128 + c * 22, 0))
            im.paste(pic(st, 'wb'[c], 13), (172 + c * 13, 0))
            for j in range(6):
                im.paste(pic(st, 'wb'[c] + 'dice' + DICE[j], SD), ((c * 6 + j) * 37, 32))
                im.paste(pic(st, 'wb'[c] + 'dice' + DICE[j], SD, True), ((c * 6 + j) * 37, 66))
        if st != 'wooden':
            im.paste(svg(st, 'board', BW, BH), (0, 100))
        im.save(os.path.join(PIECES, st + '.png'), optimize=True)


if __name__ == '__main__':
    emit() if sys.argv[1:] == ['--emit'] else main()
