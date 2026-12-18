#!/usr/bin/env python3
"""О21.6 sketch for approval: «Уголки» in the look of o21_checkers.py, with its ready pieces (men only):
    o21-corners.png  A: «Новая игра» with the layout; B: a man picked: its steps and chains of jumps; C: over the net,
                     4 x 3, black; D: two here, also on the slant; E: the end, menu «Игра»; F: the icon
    python3 docs/sketches/o21_corners.py  ->  docs/sketches/o21-corners.png
The positions and the lists are played here by the rules, so every frame is a possible one."""
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_checkers as K    # noqa: E402
from o21_checkers import H, O, G, OD, FR, TK, DK, DS, R, B, TXT, PAGE, LINE, WHITE, DIM, MENUS, ctext, LIGHT, DARK, LAST_D, SEL, DOT  # noqa: E402

HOME_W, HOME_B = (222, 178, 60), (60, 110, 190)     # the corners' borders: white's, black's


def home(side, wide):
    w = 4 if wide else 3
    return {(f, r) for f in (range(w) if side == 'w' else range(8 - w, 8)) for r in (range(3) if side == 'w' else range(5, 8))}


class Game:
    def __init__(self, wide=False, slant=False):
        self.wide, self.slant = wide, slant
        self.at = {s: p for p in 'wb' for s in home(p, wide)}
        self.side, self.log, self.last = 'w', [], ()

    def dirs(self):
        return [(1, 0), (-1, 0), (0, 1), (0, -1)] + ([(1, 1), (-1, -1), (1, -1), (-1, 1)] if self.slant else [])

    def goes(self, s):
        inside = lambda q: 0 <= q[0] < 8 and 0 <= q[1] < 8      # noqa: E731
        out, todo, seen = set(), [s], {s}
        for dx, dy in self.dirs():
            q = (s[0] + dx, s[1] + dy)
            if inside(q) and q not in self.at:
                out.add(q)
        while todo:
            c = todo.pop()
            for dx, dy in self.dirs():
                o, q = (c[0] + dx, c[1] + dy), (c[0] + 2 * dx, c[1] + 2 * dy)
                if inside(q) and q not in self.at and q not in seen and o in self.at and o != s:
                    seen.add(q)
                    todo.append(q)
        return out | (seen - {s})

    def play(self, n, stop=lambda g: False):
        for _ in range(n):
            goal = (7, 7) if self.side == 'w' else (0, 0)
            far = lambda q: abs(q[0] - goal[0]) + abs(q[1] - goal[1])       # noqa: E731
            end = home('b' if self.side == 'w' else 'w', self.wide)
            best = max(((far(s) ** 2 - far(q) ** 2 + (14 if q in end and s not in end else 0) - (30 if s in end and q not in end else 0), s, q)
                        for s, p in sorted(self.at.items()) if p == self.side for q in sorted(self.goes(s))))
            self.move(best[1], best[2])
            if stop(self):
                break
        return self

    def finish(self):                       # from the middle on: each side to the squares of the corner still free
        def left(side):
            end = home('b' if side == 'w' else 'w', self.wide)
            free = [s for s in end if self.at.get(s) != side]
            out = [s for s, p in self.at.items() if p == side and s not in end]
            return sum(min(abs(s[0] - q[0]) + abs(s[1] - q[1]) for q in free) for s in out) * 4 + sum(
                abs(s[0] - (7 if side == 'w' else 0)) + abs(s[1] - (7 if side == 'w' else 0)) for s, p in self.at.items() if p == side) + 40 * len(out)
        seen = set()
        while len(self.log) < 160 and not any(self.done(p) == (12 if self.wide else 9) for p in 'wb'):
            best = None
            for s, p in sorted(self.at.items()):
                if p != self.side:
                    continue
                for q in sorted(self.goes(s)):
                    self.at[q] = self.at.pop(s)
                    v = left(self.side) + (500 if (self.side, frozenset(k for k, w in self.at.items() if w == self.side)) in seen else 0)
                    self.at[s] = self.at.pop(q)
                    if best is None or v < best[0]:
                        best = (v, s, q)
            side = self.side
            self.move(best[1], best[2])
            seen.add((side, frozenset(k for k, w in self.at.items() if w == side)))
        return self

    def move(self, s, q):
        self.at[q] = self.at.pop(s)
        self.last = (s, q)
        self.log.append('%s-%s' % (name(s), name(q)))
        self.side = 'b' if self.side == 'w' else 'w'

    def done(self, side):
        return sum(self.at.get(s) == side for s in home('b' if side == 'w' else 'w', self.wide))

    def rows(self, n):
        k = [(i // 2 + 1, self.log[i], self.log[i + 1] if i + 1 < len(self.log) else '') for i in range(0, len(self.log), 2)]
        return k[-n:]


def name(s):
    return 'abcdefgh'[s[0]] + str(s[1] + 1)


def board(b, x, y, g, flip=False, sel=None, dots=()):
    sh = lambda f, r: (x + 50 * (7 - f if flip else f), y + 50 * (r if flip else 7 - r))    # noqa: E731
    TK.frame(b, x - 1, y - 1, 402, 402, (70, 54, 40), cut=False)
    for r in range(8):
        for f in range(8):
            px, py = sh(f, r)
            TK.rect(b, px, py, 50, 50, SEL if (f, r) == sel else LAST_D if (f, r) in g.last else LIGHT if (f + r) % 2 else DARK)
            if (f, r) in g.at:
                DS.put(b, K.piece(g.at[f, r], 50), px, py)
            if (f, r) in dots:
                TK.rect(b, px + 19, py + 21, 12, 8, DOT)
                TK.rect(b, px + 21, py + 19, 8, 12, DOT)
                TK.rect(b, px + 20, py + 20, 10, 10, DOT)
    for side, col in (('w', HOME_W), ('b', HOME_B)):
        z = [sh(*s) for s in home(side, g.wide)]
        x0, y0 = min(p[0] for p in z), min(p[1] for p in z)
        w, h = max(p[0] for p in z) + 50 - x0, max(p[1] for p in z) + 50 - y0
        for k in range(3):
            TK.frame(b, x0 + k, y0 + k, w - 2 * k, h - 2 * k, col, cut=False)
    for k in range(8):
        ctext(b, R, 12, x + 50 * k + 25, y + 415, 'abcdefgh'[7 - k if flip else k], DIM)
        ctext(b, R, 12, x - 10, y + 50 * k + 29, str(k + 1 if flip else 8 - k), DIM)


def count(b, x, y, g, side):                # at the list's top and foot: how many have come
    TK.rect(b, x, y - 1, 24, 24, DARK)      # on the board's colour: a white one is lost on the window's
    DS.put(b, K.piece(side, 22), x + 1, y)
    FR.text(b, R, 13, x + 30, y + 16, 'в углу соперника: %d из %d' % (g.done(side), 12 if g.wide else 9), TXT)


def view(b, g, status, me, opp, state, btn, flip=False, sel=None, dots=(), rows=12, **kw):
    offer = kw.pop('offer', None)
    cx, cy, cw, ch = H.chess_win(b, status, me, opp, state, kw.pop('title', 'Уголки'), **kw)
    board(b, cx + 24, cy + 44, g, flip, sel, dots)
    H.side(b, cx + 440, cy + 44, '', '', g.rows(rows), btn, **({'offer': offer} if offer else {}))
    count(b, cx + 440, cy + 44, g, 'w' if flip else 'b')
    count(b, cx + 440, cy + 44 + 318, g, 'b' if flip else 'w')
    return cx, cy


def desk():
    return O.desk_for('Уголки', ['files', 'term', 'corners'])


BTN = (('Ход назад', 'normal'), ('Сдаться', 'normal'))


def cell_a():
    b = desk()
    view(b, Game(), 'Против: компьютер (обычный) · угол 3×3', 'Андрей', 'Компьютер', 'Ваш ход', (('Ход назад', 'disabled'), ('Сдаться', 'normal')))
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
    OD.drop(b, X + 140, Y + 178, 210, 'Угол 3×3, 9 шашек')
    FR.text(b, R, 13, X, Y + 234, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 218, 210, 'Белыми')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    OD.topbar(b, 'Уголки', MENUS)
    return b


def cell_b():
    b = desk()
    g = Game().play(12)
    s = max((s for s, p in sorted(g.at.items()) if p == 'w'), key=lambda s: len(g.goes(s)))
    view(b, g, 'Против: компьютер (обычный) · угол 3×3 · ход 7 · белые', 'Андрей', 'Компьютер', 'Ваш ход', BTN, sel=s, dots=g.goes(s))
    OD.topbar(b, 'Уголки', MENUS)
    return b


def cell_c():
    b = desk()
    g = Game(wide=True).play(21)
    view(b, g, 'Партия K7Q-42M · Петя · угол 4×3 · ход 11 · чёрные', 'Андрей', 'Петя', 'Ваш ход',
         (('Ничья?', 'disabled'), ('Сдаться', 'normal')), flip=True, rows=8, title='Уголки — Петя', net=('ok', 'karabas.uk'), offer='Петя предлагает ничью')
    OD.topbar(b, 'Уголки', MENUS)
    return b


def cell_d():
    b = desk()
    g = Game(slant=True).play(10)
    s = max((s for s, p in sorted(g.at.items()) if p == 'w'), key=lambda s: len(g.goes(s)))
    view(b, g, 'Вдвоём за этим компьютером · 3×3, и наискосок · ход 6 · белые', 'Белые', 'Чёрные', 'Ходят белые', BTN, sel=s, dots=g.goes(s))
    OD.topbar(b, 'Уголки', MENUS)
    return b


def cell_e():
    b = desk()
    g = Game().play(20).finish()
    won = 'Вы выиграли!' if g.done('w') == 9 else 'Вы проиграли'
    cx, cy = view(b, g, 'Партия K7Q-42M · Петя · угол занят', 'Андрей', 'Петя', 'Партия окончена', (('Реванш', 'normal'), ('Мои партии', 'normal')),
                  rows=6, title='Уголки — Петя', net=('ok', 'karabas.uk'), turn_me=False)
    print('the end:', g.done('w'), g.done('b'), len(g.log))
    bx, by = cx + 440, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, won, TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'Угол соперника занят', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 2 : 1', DIM)
    OD.topbar(b, 'Уголки', MENUS)
    return b


def icon(n, var='C'):
    """the ready men on the board's squares. A: three white ones in their corner, a black one opposite; B: a white one
    jumps over a black one; C: one white, one black, corner to corner"""
    N = 384
    q = {'A': 3, 'B': 3, 'C': 2}[var]
    c = N // q
    sq = Image.new('RGBA', (N, N), LIGHT + (255,))
    d = ImageDraw.Draw(sq)
    for r in range(q):
        for f in range(q):
            if (f + r + q) % 2 == 0:
                d.rectangle([f * c, r * c, f * c + c - 1, r * c + c - 1], fill=DARK + (255,))
    m = Image.new('L', (N, N), 0)
    ImageDraw.Draw(m).rounded_rectangle([N * .04, N * .04, N * .96, N * .96], radius=N * .17, fill=255)

    def put(p, f, r, k=.86):
        g = K.render('fabirovsky', p)
        g = g.crop(g.getbbox()).resize((int(c * k), int(c * k)), Image.LANCZOS)
        sq.alpha_composite(g, (int(f * c + c * (1 - k) / 2), int(r * c + c * (1 - k) / 2)))
    if var == 'A':
        for p, f, r in (('w', 0, 2), ('w', 1, 2), ('w', 0, 1), ('b', 2, 0)):
            put(p, f, r)
    elif var == 'B':
        d.ellipse([2 * c + c * .3, c + c * .3, 3 * c - c * .3, 2 * c - c * .3], fill=DOT + (255,))
        put('w', 0, 1, .96)
        put('b', 1, 1, .96)
    else:
        put('w', 0, 1, .84)
        put('b', 1, 0, .84)
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    im.paste(sq, (0, 0), m)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 70, 100, 660, 330, 'Значок', True, ('close',))
    for i, v in enumerate('ABC'):
        x, y = cx + 40 + i * 210, cy + 30
        FR.text(b, B, 13, x, y + 10, v, TXT)
        big = icon(48, v).resize((144, 144), Image.NEAREST)
        DS.put(b, big, x, y + 24)
        for n, dx in ((48, 0), (24, 62), (16, 100)):
            DS.put(b, icon(n, v), x + dx, y + 190 + (48 - n) // 2)
    return b


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: icon(n) if kind == 'corners' else _prev(kind, n)


def main():
    OD.sheet('О21.6: «Уголки» (800×600, 1:1)',
             [('A: «Новая игра»: правила — угол 3×3, угол 4×3 или 3×3 с ходами наискосок', cell_a()),
              ('B: выбрана шашка: точки — шаги и все клетки, куда можно допрыгать за ход', cell_b()),
              ('C: по сети, угол 4×3 (12 шашек), чёрными; соперник предложил ничью', cell_c()),
              ('D: вдвоём, шаги и прыжки ещё и наискосок', cell_d()),
              ('E: конец партии', cell_e()),
              ('F: значок: A, B или C (втрое крупнее и 48 / 24 / 16)', cell_f())],
             [
              'Цель — первым занять всеми шашками угол соперника. Жёлтая рамка — угол белых, синяя — угол чёрных.',
              'Ход: шаг на соседнюю клетку или прыжки через свои и чужие шашки, сколько угодно подряд; ничего не бьётся.',
              'Ход — щелчок сразу по последней клетке или перетаскивание; запись — откуда-куда (b2-d4): путь на итог не влияет.',
              'Если белые заняли угол первыми, чёрные делают ещё один ход: успели — ничья.',
              'Против отсиживания: после 40-го хода шашка в своём углу — поражение; на 80-м ходу побеждает тот, у кого в чужом углу больше.',
              'Фигуры — те же три набора «Шашек», меню «Игра» то же; рекорды — по правилам и уровням.'],
             'o21-corners.png')


def emit():
    """the program's pictures, committed: icon.png, the About box's cnpics.h (the pieces: Checkers' file)"""
    app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'corners')
    im = icon(48)
    im.save(os.path.join(app, 'icon.png'))
    out = ['/* generated by docs/sketches/o21_corners.py --emit (the approved sketch o21-corners.png): do not edit. ARGB4444. */']
    out += O.c_table('icon48', im, 'the icon: a white man, a black one, corner to corner (fabirovsky)')
    open(os.path.join(app, 'cnpics.h'), 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    emit() if sys.argv[1:] == ['--emit'] else main()
