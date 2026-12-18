#!/usr/bin/env python3
"""О21.5 sketch for approval: «Шашки» in the look of o21_chess.py:
    o21-checkers.png  A: «Новая игра» with the rules; B: Russian, a capture must be made; C: over the net, international
                      10 x 10, a draw offered; D: two here, a king; E: the end, menu «Игра»; F: the sets, the icon
    python3 docs/sketches/o21_checkers.py  ->  docs/sketches/o21-checkers.png"""
import io
import os
import subprocess
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_chess as H       # noqa: E402
from o21_chess import O, G, OD, FR, TK, DK, DS, R, B, TXT, ACC, PAGE, LINE, WHITE, DIM, MENUS, ctext, LIGHT, DARK, LAST_D, SEL, DOT  # noqa: E402

PIECES = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'checkers', 'pieces')   # as published (lidraughts); README.md there
SETS = (('fabirovsky', 'Классические'), ('flat', 'Деревянные'), ('wide_crown', 'Объёмные'))
NAMES = {'w': 'wM', 'W': 'wK', 'b': 'bM', 'B': 'bK'}
MUST = (60, 110, 190)
raw, cache = {}, {}


def render(st, p):
    if (st, p) not in raw:
        f = os.path.join(PIECES, st, NAMES[p])
        if os.path.exists(f + '.svg'):
            raw[st, p] = Image.open(io.BytesIO(subprocess.run(['rsvg-convert', '-w', '512', '-h', '512', '-a', f + '.svg'], check=True,
                                                              stdout=subprocess.PIPE).stdout)).convert('RGBA')
        else:
            raw[st, p] = Image.open(f + '.png').convert('RGBA')
    return raw[st, p]


def piece(p, n, st='fabirovsky'):
    if (p, n, st) not in cache:
        m = n if n < 30 else n - 4
        q = render(st, p).resize((m, m), Image.LANCZOS)
        im = Image.new('RGBA', (n, n), (0, 0, 0, 0))
        im.alpha_composite(q, ((n - q.width) // 2, (n - q.height) // 2))
        cache[p, n, st] = DS.to4444(im)
    return cache[p, n, st]


def sq(s, n):
    """'c3' on 8 x 8, a number on 10 x 10 -> column, row from the top"""
    if isinstance(s, int):
        r = (s - 1) // 5
        return 2 * ((s - 1) % 5) + (1 - r % 2), r
    return 'abcdefgh'.index(s[0]), n - int(s[1])


def board(b, x, y, at, n=8, flip=False, last=(), sel=None, dots=(), must=(), st='fabirovsky'):
    c = 400 // n
    at = {sq(k, n): v for k, v in at.items()}
    last, dots, must = [[sq(s, n) for s in q] for q in (last, dots, must)]
    TK.frame(b, x - 1, y - 1, 402, 402, (70, 54, 40), cut=False)
    for r in range(n):
        for f in range(n):
            px, py = x + c * (n - 1 - f if flip else f), y + c * (n - 1 - r if flip else r)
            dark = (r + f) % 2
            col = LIGHT if not dark else LAST_D if (f, r) in last else DARK
            if sel and (f, r) == sq(sel, n):
                col = SEL
            TK.rect(b, px, py, c, c, col)
            if (f, r) in must:
                for k in range(3):
                    TK.frame(b, px + k, py + k, c - 2 * k, c - 2 * k, MUST, cut=False)
            if (f, r) in at:
                DS.put(b, piece(at[(f, r)], c, st), px, py)
            if (f, r) in dots:
                TK.rect(b, px + c // 2 - 6, py + c // 2 - 4, 12, 8, DOT)
                TK.rect(b, px + c // 2 - 4, py + c // 2 - 6, 8, 12, DOT)
                TK.rect(b, px + c // 2 - 5, py + c // 2 - 5, 10, 10, DOT)
    for k in range(n):
        if n == 8:
            ctext(b, R, 12, x + c * k + c // 2, y + 415, 'abcdefgh'[7 - k if flip else k], DIM)
            ctext(b, R, 12, x - 10, y + c * k + c // 2 + 4, str(k + 1 if flip else 8 - k), DIM)
    if n == 10:                             # the numbers of the squares at the edges, as the notation has them
        for s in (1, 2, 3, 4, 5, 46, 47, 48, 49, 50):
            f, r = sq(s, 10)
            px = x + c * (9 - f if flip else f) + c // 2
            ctext(b, R, 12, px, y + 415 if (r == 9) != flip else y - 4, str(s), DIM)
        for s in (6, 16, 26, 36, 15, 25, 35, 45):
            f, r = sq(s, 10)
            left = (f < 5) != flip
            ctext(b, R, 12, x - 11 if left else x + 411, y + c * (9 - r if flip else r) + c // 2 + 4, str(s), DIM)


def taken(b, x, y, p, k):
    if k:                                   # on the board's colour: white ones are lost on the window's
        TK.rect(b, x, y - 1, 15 * (k - 1) + 24, 24, DARK)
        x += 1
    for i in range(k):
        DS.put(b, piece(p, 22), x + 15 * i, y)


def win(b, status, me, opp, state, **kw):
    return H.chess_win(b, status, me, opp, state, kw.pop('title', 'Шашки'), **kw)


RU8 = {s: 'b' for s in 'b8 d8 f8 h8 a7 c7 e7 f6 h6 d4'.split()}
RU8.update({s: 'w' for s in 'a3 c3 e3 g3 b2 d2 f2 h2 a1 c1 e1'.split()})
START = {s: 'b' for s in 'b8 d8 f8 h8 a7 c7 e7 g7 b6 d6 f6 h6'.split()}
START.update({s: 'w' for s in 'a3 c3 e3 g3 b2 d2 f2 h2 a1 c1 e1 g1'.split()})
IN10 = {s: 'b' for s in range(1, 21) if s not in (14, 19)}
IN10[23] = 'b'
IN10.update({s: 'w' for s in range(31, 51) if s != 37})


def cell_a():
    b = O.desk_for('Шашки', ['files', 'term', 'checkers'])
    cx, cy, cw, ch = win(b, 'Против: компьютер (обычный) · русские', 'Андрей', 'Компьютер', 'Ваш ход')
    board(b, cx + 24, cy + 44, START)
    H.side(b, cx + 440, cy + 44, '', '', [], (('Ход назад', 'disabled'), ('Сдаться', 'normal')))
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
    OD.drop(b, X + 140, Y + 178, 210, 'Русские')
    FR.text(b, R, 13, X, Y + 234, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 218, 210, 'Белыми')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    OD.topbar(b, 'Шашки', MENUS)
    return b


def cell_b():
    b = O.desk_for('Шашки', ['files', 'term', 'checkers'])
    cx, cy, cw, ch = win(b, 'Нужно бить · русские · ход 6 · белые', 'Андрей', 'Компьютер', 'Ваш ход')
    board(b, cx + 24, cy + 44, RU8, last=('c5', 'd4'), sel='c3', dots=('e5', 'g7'), must=('e3',))
    H.side(b, cx + 440, cy + 44, '', '', [(1, 'g3-h4', 'b6-a5'), (2, 'h4-g5', 'h6:f4'), (3, 'e3:g5', 'd6-c5'), (4, 'f2-e3', 'g7-h6'),
                                          (5, 'h2-g3', 'c5-d4')], (('Ход назад', 'normal'), ('Сдаться', 'normal')))
    taken(b, cx + 440, cy + 44, 'w', 1)
    taken(b, cx + 440, cy + 44 + 318, 'b', 2)
    G.cursor_at(b, cx + 24 + 6 * 50 + 30, cy + 44 + 50 + 28)
    OD.topbar(b, 'Шашки', MENUS)
    return b


def cell_c():
    b = O.desk_for('Шашки', ['files', 'term', 'checkers'])
    cx, cy, cw, ch = win(b, 'Партия K7Q-42M · Петя · международные · ход 3 · чёрные', 'Андрей', 'Петя', 'Ваш ход',
                         title='Шашки — Петя', net=('ok', 'karabas.uk'))
    board(b, cx + 24, cy + 48, IN10, n=10, flip=True, last=(37, 32))
    H.side(b, cx + 440 + 8, cy + 44, '', '', [(1, '32-28', '19-23'), (2, '28x19', '14x23'), (3, '37-32', '')],
           (('Ничья?', 'disabled'), ('Сдаться', 'normal')), offer='Петя предлагает ничью')
    taken(b, cx + 448, cy + 44, 'b', 1)
    taken(b, cx + 448, cy + 44 + 318, 'w', 1)
    OD.topbar(b, 'Шашки', MENUS)
    return b


def cell_d():
    b = O.desk_for('Шашки', ['files', 'term', 'checkers'])
    cx, cy, cw, ch = win(b, 'Вдвоём за этим компьютером · русские · ход 38 · белые', 'Белые', 'Чёрные', 'Ходят белые')
    board(b, cx + 24, cy + 44, {'c3': 'W', 'h2': 'w', 'b8': 'B', 'a7': 'b'}, last=('e5', 'b8'), sel='c3',
          dots=('b2', 'a1', 'd4', 'e5', 'f6', 'g7', 'h8', 'b4', 'a5', 'd2', 'e1'))
    H.side(b, cx + 440, cy + 44, '', '', [(34, 'g7-h8', 'f4-g3'), (35, 'h8-a1', 'g3-f2'), (36, 'a1-d4', 'f2-e1'), (37, 'd4-c3', 'e5-b8')],
           (('Ход назад', 'normal'), ('Сдаться', 'normal')))
    taken(b, cx + 440, cy + 44, 'w', 10)
    taken(b, cx + 440, cy + 44 + 318, 'b', 10)
    OD.topbar(b, 'Шашки', MENUS)
    return b


def cell_e():
    b = O.desk_for('Шашки', ['files', 'term', 'checkers'])
    cx, cy, cw, ch = win(b, 'Партия K7Q-42M · Петя · ходов нет', 'Андрей', 'Петя', 'Партия окончена', title='Шашки — Петя',
                         net=('ok', 'karabas.uk'), turn_me=False)
    board(b, cx + 24, cy + 44, {'f6': 'W', 'g5': 'w', 'c1': 'w', 'h6': 'b'}, last=('a1', 'f6'))
    H.side(b, cx + 440, cy + 44, '', '', [(40, 'c3-a1', 'd2-e1'), (41, 'a1:f6', '')], (('Реванш', 'normal'), ('Мои партии', 'normal')))
    bx, by = cx + 440, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, 'Вы выиграли!', TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'У соперника нет ходов', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 2 : 1', DIM)
    taken(b, cx + 440, cy + 44 + 318, 'b', 11)
    OD.topbar(b, 'Шашки', MENUS)
    items = (('Новая…', 'F2'), ('Пригласить по сети…', ''), ('Войти по коду…', ''), ('Мои партии…', 'F5'), ('Рекорды…', ''), None,
             ('Ход назад', 'Ctrl+Z'), ('Предложить ничью', ''), ('Сдаться', ''), None,
             ('Перевернуть доску', 'F'), ('Показывать ходы', '', True), ('Звук', '', True), None,
             ('Фигуры: Классические', '', True), ('Фигуры: Деревянные', ''), ('Фигуры: Объёмные', ''), None,
             ('Копировать ходы', 'Ctrl+C'), ('Закрыть', 'Ctrl+W'))
    mx, my, mw = 76, 24, 220
    mh = sum(9 if i is None else 22 for i in items) + 8
    FR.shadow(b, (mx, my, mw, mh))
    TK.rect(b, mx, my, mw, mh, WHITE)
    TK.frame(b, mx, my, mw, mh, LINE, cut=False)
    yy = my + 4
    for i in items:
        if i is None:
            TK.rect(b, mx + 8, yy + 4, mw - 16, 1, LINE)
            yy += 9
            continue
        off = i[0] in ('Ход назад', 'Предложить ничью', 'Сдаться')
        FR.text(b, R, 13, mx + 26, yy + 16, i[0], TK.TXT_OFF if off else TXT)
        if len(i) > 2:
            for q in range(9):                 # a check mark
                TK.rect(b, mx + 9 + q, yy + (11 + q if q < 4 else 17 - q), 1, 2, TXT)
        if i[1]:
            FR.text(b, R, 13, mx + mw - 12 - FR.width(R, 13, i[1]), yy + 16, i[1], DIM)
        yy += 22
    return b


def icon(n, var='A'):
    """the ready pieces on the board's squares. A: a black king; B: a wooden man over a dark one; C: the stack with a crown"""
    N = 384
    im4 = Image.new('RGBA', (N, N), LIGHT + (255,))
    d = ImageDraw.Draw(im4)
    d.rectangle([N // 2, 0, N, N // 2 - 1], fill=DARK + (255,))
    d.rectangle([0, N // 2, N // 2 - 1, N], fill=DARK + (255,))
    m = Image.new('L', (N, N), 0)
    ImageDraw.Draw(m).rounded_rectangle([N * .04, N * .04, N * .96, N * .96], radius=N * .17, fill=255)
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    im.paste(im4, (0, 0), m)

    def put(st, p, size, cx, cy):
        q = render(st, p)
        q = q.crop(q.getbbox())
        k = size / max(q.size)
        q = q.resize((round(q.width * k), round(q.height * k)), Image.LANCZOS)
        im.alpha_composite(q, (int(cx - q.width / 2), int(cy - q.height / 2)))
    if var == 'A':
        put('fabirovsky', 'B', 300, N / 2, N / 2)
    elif var == 'B':
        put('flat', 'b', 216, 246, 138)
        put('flat', 'w', 216, 138, 246)
    else:
        put('wide_crown', 'B', 300, N / 2, N / 2)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 70, 50, 660, 480, 'Фигуры и значок', True, ('close',))
    for k, (st, name) in enumerate(SETS):
        y = cy + 20 + k * 118
        FR.text(b, B, 13, cx + 20, y + 54, name, TXT)
        for n, x0 in ((50, 130), (40, 360)):
            for r, ps in enumerate((' w W', 'b B ')):
                for j, p in enumerate(ps):
                    x, yy = cx + x0 + j * n, y + r * n
                    TK.rect(b, x, yy, n, n, DARK if (j + r) % 2 else LIGHT)
                    if p != ' ':
                        DS.put(b, piece(p, n, st), x, yy)
        FR.text(b, R, 12, cx + 540, y + 54, st, DIM)
    y = cy + 384
    FR.text(b, B, 13, cx + 20, y + 30, 'Значок', TXT)
    for i, v in enumerate('ABC'):
        FR.text(b, B, 13, cx + 130 + i * 165, y + 30, v, TXT)
        for n, dx in ((48, 20), (24, 78), (16, 110)):
            DS.put(b, icon(n, v), cx + 130 + i * 165 + dx, y + (48 - n) // 2)
    return b


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: icon(n) if kind == 'checkers' else _prev(kind, n)


def main():
    OD.sheet('О21.5: «Шашки» (800×600, 1:1)',
             [('A: «Новая игра»: правила — русские, международные или английские', cell_a()),
              ('B: нужно бить: выбрана c3 (c3:e5:g7), синей рамкой — другая шашка, которая тоже может бить', cell_b()),
              ('C: по сети, международные 10×10, чёрными; соперник предложил ничью', cell_c()),
              ('D: вдвоём: ход дамкой', cell_d()),
              ('E: конец партии, меню «Игра»', cell_e()),
              ('F: три готовых набора (клетка 8×8 и 10×10) и значок: A, B или C', cell_f())],
             [
              'Русские: 8×8, дамка ходит и бьёт через всю доску, шашка бьёт и назад, бить обязательно, выбор взятия свободный.',
              'Международные: 10×10, по 20 шашек, нужно бить больше всего фигур; шашка, прошедшая последний ряд в бою, остаётся шашкой.',
              'Английские: 8×8, первыми ходят чёрные, дамка ходит на одну клетку, шашка назад не бьёт.',
              'Взятие из нескольких прыжков: щелчок сразу по последней клетке, если путь один, или по клеткам подряд.',
              'Запись: русские — c3:e5, международные и английские — номера клеток (32-28, 28x19).',
              'Остальное — как в «Шахматах»: компьютер в своей задаче, ход назад, ничья, сеть, рекорды (по видам правил).'],
             'o21-checkers.png')


def emit():
    """the program's pictures, committed (the build needs no rsvg): pieces/<set>.png (man, king white, then black: 50 x 50 in
    a row, under them 40 x 40 and 22 x 22), icon.png, the About box's ckpics.h"""
    app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'checkers')
    for st, _ in SETS:
        im = Image.new('RGBA', (200, 112), (0, 0, 0, 0))
        for k, p in enumerate('wWbB'):
            for n, y in ((50, 0), (40, 50), (22, 90)):
                im.paste(piece(p, n, st), (k * n, y))
        im.save(os.path.join(PIECES, st + '.png'))
    im = icon(48)
    im.save(os.path.join(app, 'icon.png'))
    out = ['/* generated by docs/sketches/o21_checkers.py --emit (the approved sketch o21-checkers.png): do not edit. ARGB4444. */']
    out += O.c_table('icon48', im, 'the icon: the black king of fabirovsky')
    open(os.path.join(app, 'ckpics.h'), 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    emit() if sys.argv[1:] == ['--emit'] else main()
