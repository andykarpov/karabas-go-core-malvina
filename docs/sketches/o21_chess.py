#!/usr/bin/env python3
"""О21.4 sketch for approval: «Шахматы» in the look of o21_games.py:
    o21-chess.png  A: «Новая игра»; B: against the computer, a knight picked; C: over the net, black, a draw offered;
                   D: a pawn promoted; E: mate, menu «Игра»; F: the pieces in three sets, the icon in two variants
    python3 docs/sketches/o21_chess.py  ->  docs/sketches/o21-chess.png"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o21_games as O       # noqa: E402
from o21_games import G, OD, FR, TK, DK, DS, R, B, TXT, ACC, ACC_L, PAGE, LINE, WHITE, DIM, MENUS, ctext  # noqa: E402

LIGHT, DARK = (238, 226, 204), (172, 134, 98)
LAST_L, LAST_D = (240, 222, 130), (204, 172, 74)
SEL = (126, 168, 92)
RED = (214, 70, 60)
DOT = (92, 128, 70)
C = 50
FONTS = {1: '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',
         2: '/usr/share/fonts/truetype/freefont/FreeSerif.ttf',
         3: '/usr/share/fonts/truetype/noto/NotoSansSymbols2-Regular.ttf'}
KIND = 'kqrbnp'
cache = {}


def piece(p, n, st=1):
    """a piece p (FEN letter) in an n x n cell: the filled figure, its outline over it"""
    key = (p, n, st)
    if key in cache:
        return cache[key]
    S = 6
    k = KIND.index(p.lower())
    f = ImageFont.truetype(FONTS[st], int(n * S * {1: .86, 2: .98, 3: .84}[st]))
    solid, line = chr(0x265A + k), chr(0x2654 + k)
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = d.textbbox((0, 0), solid, font=f)
    x, y = (n * S - x1 - x0) / 2, n * S * .88 - y1
    w = int(S * n / 42)
    if p.isupper():
        d.text((x, y), solid, font=f, fill=(252, 250, 244, 255), stroke_width=w, stroke_fill=(40, 34, 30, 255))
        d.text((x, y), line, font=f, fill=(40, 34, 30, 255))
    else:
        d.text((x, y), solid, font=f, fill=(44, 40, 42, 255), stroke_width=w, stroke_fill=(16, 14, 16, 255))
        if st == 1:                        # light lines inside
            m = Image.new('L', im.size, 0)
            ImageDraw.Draw(m).text((x, y), line, font=f, fill=90)
            im.paste((150, 146, 150, 255), (0, 0), Image.composite(m, Image.new('L', im.size, 0), im.split()[3]))
    cache[key] = DS.to4444(im.resize((n, n), Image.LANCZOS))
    return cache[key]


def sq(s):
    return 'abcdefgh'.index(s[0]), 8 - int(s[1])


def board(b, x, y, fen, flip=False, last=(), sel=None, dots=(), rings=(), check=None, st=1):
    at = {}
    for r, row in enumerate(fen.split('/')):
        c = 0
        for ch in row:
            if ch.isdigit():
                c += int(ch)
            else:
                at[(c, r)] = ch
                c += 1
    pos = lambda c, r: (x + C * (7 - c if flip else c), y + C * (7 - r if flip else r))
    last, dots, rings = [sq(s) for s in last], [sq(s) for s in dots], [sq(s) for s in rings]
    TK.frame(b, x - 1, y - 1, 8 * C + 2, 8 * C + 2, (70, 54, 40), cut=False)
    for r in range(8):
        for c in range(8):
            px, py = pos(c, r)
            dark = (r + c) % 2
            col = (LAST_D if dark else LAST_L) if (c, r) in last else (DARK if dark else LIGHT)
            if sel and (c, r) == sq(sel):
                col = SEL
            if check and (c, r) == sq(check):
                col = RED
            TK.rect(b, px, py, C, C, col)
            if (c, r) in rings:
                for k in range(4):
                    TK.frame(b, px + k, py + k, C - 2 * k, C - 2 * k, DOT, cut=False)
            if (c, r) in at:
                DS.put(b, piece(at[(c, r)], C, st), px, py)
            if (c, r) in dots:
                TK.rect(b, px + C // 2 - 6, py + C // 2 - 4, 12, 8, DOT)
                TK.rect(b, px + C // 2 - 4, py + C // 2 - 6, 8, 12, DOT)
                TK.rect(b, px + C // 2 - 5, py + C // 2 - 5, 10, 10, DOT)
    for k in range(8):
        ctext(b, R, 12, x + C * k + C // 2, y + 8 * C + 15, 'abcdefgh'[7 - k if flip else k], DIM)
        ctext(b, R, 12, x - 10, y + C * k + C // 2 + 4, str(k + 1 if flip else 8 - k), DIM)


def chess_win(b, status, me, opp, state, title='Шахматы', net=None, turn_me=True):
    cx, cy, cw, ch = OD.win(b, 70, 30, 662, 514, title, True, ('min', 'close'))
    OD.status(b, cx, cy + ch - 24, cw, status)
    O.who_bar(b, cx, cy, cw, me, opp, state, net=net, turn_me=turn_me)
    return cx, cy, cw, ch


def side(b, x, y, up, down, moves, buttons, adv=('', ''), hot=True, offer=None):
    """right of the board: what each side took, the moves, the buttons"""
    w = 206
    for k, (names, a) in enumerate(((up, adv[0]), (down, adv[1]))):
        yy = y if k == 0 else y + 318
        px = x
        for p in names:
            DS.put(b, piece(p, 22), px, yy)
            px += 13
        if a:
            FR.text(b, R, 12, px + 10, yy + 16, a, DIM)
    ly, lh = y + 28, 284 if not offer else 196
    TK.rect(b, x, ly, w, lh, WHITE)
    TK.frame(b, x, ly, w, lh, LINE, cut=False)
    show = moves[-(lh // 20):]
    for k, (n, a, c) in enumerate(show):
        yy = ly + 4 + 20 * k
        end = k == len(show) - 1 and hot
        if end:
            TK.rect(b, x + (40 if not c else 118), yy, 76, 19, (220, 232, 250))
        FR.text(b, R, 13, x + 8, yy + 14, '%d.' % n, DIM)
        FR.text(b, B if end and not c else R, 13, x + 46, yy + 14, a, TXT)
        if c:
            FR.text(b, B if end else R, 13, x + 124, yy + 14, c, TXT)
    if offer:
        oy = ly + lh + 6
        TK.rect(b, x, oy, w, 78, (240, 248, 240))
        TK.frame(b, x, oy, w, 78, (40, 150, 70), cut=False)
        ctext(b, B, 13, x + w // 2, oy + 22, offer, (40, 150, 70))
        TK.button(b, x + 8, oy + 40, 92, 'Принять', 'normal', False, default=True)
        TK.button(b, x + w - 100, oy + 40, 92, 'Нет', 'normal', False)
    for k, (t, st) in enumerate(buttons):
        TK.button(b, x + k * 106, y + 354, 100, t, st, False)


ITALIAN = 'r1bqk1nr/pppp1ppp/2n5/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R'
IT_MOVES = [(1, 'e4', 'e5'), (2, 'Кf3', 'Кc6'), (3, 'Сc4', 'Сc5')]


def cell_a():
    b = O.desk_for('Шахматы', ['files', 'term', 'chess'])
    cx, cy, cw, ch = chess_win(b, 'Против: компьютер (обычный)', 'Андрей', 'Компьютер', 'Ваш ход')
    board(b, cx + 24, cy + 44, 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR')
    side(b, cx + 440, cy + 44, '', '', [], (('Ход назад', 'disabled'), ('Сдаться', 'normal')))
    ax, ay, aw, ah = 200, 120, 400, 312
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Новая игра', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    X, Y = ax + 20, ay + 50
    FR.text(b, B, 13, X, Y, 'Соперник', TXT)
    TK.radio(b, X, Y + 12, 'Компьютер', True)
    FR.text(b, R, 13, X + 140, Y + 25, 'уровень', DIM)
    OD.drop(b, X + 200, Y + 9, 150, 'Обычный')
    TK.radio(b, X, Y + 44, 'Человек за этим компьютером', False)
    TK.radio(b, X, Y + 76, 'По сети — пригласить по коду', False)
    TK.radio(b, X, Y + 108, 'По сети — войти по коду друга', False)
    TK.label(b, X + 24, Y + 152, 'Ваше имя в сети:', DIM)
    TK.field(b, X + 140, Y + 136, 210, 'Андрей', 'normal')
    FR.text(b, B, 13, X, Y + 194, 'Я играю', TXT)
    OD.drop(b, X + 140, Y + 178, 210, 'Белыми')
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    OD.topbar(b, 'Шахматы', MENUS)
    return b


def cell_b():
    b = O.desk_for('Шахматы', ['files', 'term', 'chess'])
    cx, cy, cw, ch = chess_win(b, 'Против: компьютер (обычный) · ход 4 · белые', 'Андрей', 'Компьютер', 'Ваш ход')
    board(b, cx + 24, cy + 44, ITALIAN, last=('f8', 'c5'), sel='f3', dots=('d4', 'g5', 'h4', 'g1'), rings=('e5',))
    side(b, cx + 440, cy + 44, '', '', IT_MOVES, (('Ход назад', 'normal'), ('Сдаться', 'normal')))
    G.cursor_at(b, cx + 24 + 6 * C + 28, cy + 44 + 3 * C + 26)
    OD.topbar(b, 'Шахматы', MENUS)
    return b


def cell_c():
    b = O.desk_for('Шахматы', ['files', 'term', 'chess'])
    cx, cy, cw, ch = chess_win(b, 'Партия K7Q-42M · Петя · ход 5 · чёрные', 'Андрей', 'Петя', 'Ваш ход',
                               'Шахматы — Петя', ('ok', 'karabas.uk'))
    board(b, cx + 24, cy + 44, 'r1bqk2r/pppp1ppp/2n2n2/2b1N3/2B1P3/3P4/PPP2PPP/RNBQK2R', flip=True, last=('f3', 'e5'))
    side(b, cx + 440, cy + 44, 'p', '', IT_MOVES + [(4, 'd3', 'Кf6'), (5, 'К:e5', '')], (('Ничья?', 'disabled'), ('Сдаться', 'normal')),
         adv=('+1', ''), offer='Петя предлагает ничью')
    OD.topbar(b, 'Шахматы', MENUS)
    return b


def cell_d():
    b = O.desk_for('Шахматы', ['files', 'term', 'chess'])
    cx, cy, cw, ch = chess_win(b, 'Пешка дошла: выберите фигуру (Esc — отменить ход)', 'Белые', 'Чёрные', 'Ходят белые')
    board(b, cx + 24, cy + 44, '8/4P3/8/1k6/8/5K2/p7/8', sel='e7', rings=('e8',))
    side(b, cx + 440, cy + 44, 'PPPPPPPNNBBRRQ', 'pppppppnnbbrrq', [(k, *m) for k, m in enumerate(
        (('e4', 'a5'), ('e5', 'a4'), ('e6', 'a3'), ('e7', 'Крb5'), ('Крf3', 'a2')), 41)],
        (('Ход назад', 'normal'), ('Сдаться', 'normal')))
    px, py = cx + 24 + 4 * C - 2, cy + 44 + C + 4
    FR.shadow(b, (px, py, 4 * C + 4, C + 4))
    TK.rect(b, px, py, 4 * C + 4, C + 4, WHITE)
    TK.frame(b, px, py, 4 * C + 4, C + 4, ACC, cut=False)
    TK.rect(b, px + 2, py + 2, C, C, (220, 232, 250))
    for k, p in enumerate('QRBN'):
        DS.put(b, piece(p, C), px + 2 + k * C, py + 2)
    G.cursor_at(b, px + 30, py + 30)
    OD.topbar(b, 'Шахматы', MENUS)
    return b


def cell_e():
    b = O.desk_for('Шахматы', ['files', 'term', 'chess'])
    cx, cy, cw, ch = chess_win(b, 'Партия K7Q-42M · Петя · мат на 4-м ходу', 'Андрей', 'Петя', 'Партия окончена',
                               'Шахматы — Петя', ('ok', 'karabas.uk'), turn_me=False)
    board(b, cx + 24, cy + 44, 'r1bqkb1r/pppp1Qpp/2n2n2/4p3/2B1P3/8/PPPP1PPP/RNB1K1NR', last=('h5', 'f7'), check='e8')
    side(b, cx + 440, cy + 44, '', 'p', [(1, 'e4', 'e5'), (2, 'Сc4', 'Кc6'), (3, 'Фh5', 'Кf6'), (4, 'Ф:f7×', '')],
         (('Реванш', 'normal'), ('Мои партии', 'normal')), adv=('', '+1'))
    bx, by = cx + 440, cy + 44 + 180
    TK.rect(b, bx + 1, by, 204, 130, (246, 248, 252))
    TK.rect(b, bx + 1, by, 204, 1, LINE)
    ctext(b, B, 18, bx + 103, by + 40, 'Вы выиграли!', TXT)
    ctext(b, R, 13, bx + 103, by + 66, 'Мат', DIM)
    ctext(b, R, 13, bx + 103, by + 90, 'Счёт с соперником: 3 : 4', DIM)
    OD.topbar(b, 'Шахматы', MENUS)
    items = (('Новая…', 'F2'), ('Пригласить по сети…', ''), ('Войти по коду…', ''), ('Мои партии…', 'F5'), ('Рекорды…', ''), None,
             ('Ход назад', 'Ctrl+Z'), ('Предложить ничью', ''), ('Сдаться', ''), None,
             ('Перевернуть доску', 'F'), ('Показывать ходы', '', True), ('Звук', '', True), None,
             ('Копировать ходы', 'Ctrl+C'), ('Закрыть', 'Ctrl+W'))
    mx, my, mw = 88, 24, 220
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


def icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    OL = (20, 24, 30, 255)
    if var == 'A':                         # a corner of the board, the knight on it
        d.rounded_rectangle([2 * S, 2 * S, 30 * S, 30 * S], radius=3 * S, fill=DARK + (255,), outline=OL, width=S)
        for r in range(2):
            d.rectangle([(3 + 13 * r) * S, (3 + 13 * r) * S, (15 + 14 * r) * S, (15 + 14 * r) * S], fill=LIGHT + (255,))
        im.alpha_composite(piece('N', 30 * S // 4).resize((28 * S, 28 * S), Image.LANCZOS), (2 * S, 1 * S))
    else:                                  # the white king, the black one behind
        im.alpha_composite(piece('k', 60).resize((24 * S, 24 * S), Image.LANCZOS), (9 * S, 2 * S))
        im.alpha_composite(piece('K', 60).resize((27 * S, 27 * S), Image.LANCZOS), (-1 * S, 4 * S)) if False else \
            im.paste(piece('K', 60).resize((27 * S, 27 * S), Image.LANCZOS), (0, 4 * S), piece('K', 60).resize((27 * S, 27 * S), Image.LANCZOS))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 70, 50, 660, 480, 'Фигуры и значок', True, ('close',))
    for k, st in enumerate((1, 2, 3)):
        y = cy + 20 + k * 118
        FR.text(b, B, 13, cx + 20, y + 54, 'Набор %d' % st, TXT)
        for r, ps in enumerate(('KQRBNP', 'kqrbnp')):
            for j, p in enumerate(ps):
                x, yy = cx + 110 + j * C, y + r * C
                TK.rect(b, x, yy, C, C, DARK if (j + r) % 2 else LIGHT)
                DS.put(b, piece(p, C, st), x, yy)
        FR.text(b, R, 12, cx + 430, y + 54, {1: 'из DejaVu Sans', 2: 'из FreeSerif', 3: 'из Noto Symbols 2'}[st], DIM)
    y = cy + 384
    FR.text(b, B, 13, cx + 20, y + 30, 'Значок', TXT)
    for j, var in enumerate('AB'):
        x = cx + 110 + j * 220
        DS.put(b, icon(var, 48), x, y)
        DS.put(b, icon(var, 24), x + 60, y + 12)
        DS.put(b, icon(var, 16), x + 92, y + 16)
        FR.text(b, R, 12, x + 120, y + 30, var, TXT)
    return b


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: icon('A', n) if kind == 'chess' else _prev(kind, n)


def main():
    OD.sheet('О21.4: «Шахматы» (800×600, 1:1)',
             [('A: «Новая игра»: соперник, уровень, цвет', cell_a()),
              ('B: против компьютера: выбран конь, точки — куда можно, рамка — взятие; жёлтым — последний ход', cell_b()),
              ('C: по сети, чёрными (доска повёрнута): соперник предложил ничью', cell_c()),
              ('D: вдвоём за этим компьютером: превращение пешки', cell_d()),
              ('E: мат (король красным), меню «Игра»', cell_e()),
              ('F: три набора фигур (в кадрах набор 1), два значка (в Dock — A)', cell_f())],
             [
              'Ход: щелчок по фигуре и по клетке, или тянуть мышью; с клавиатуры — стрелки и Enter. Рокировка — ход королём на две клетки.',
              'Справа: взятые фигуры и перевес, запись ходов (Кр Ф Л С К), кнопки. «Ход назад» — только против компьютера и вдвоём.',
              'Компьютер думает в своей задаче: окно не замирает, в строке состояния «Компьютер думает…».',
              'Ничья сама: пат, троекратное повторение, 50 ходов, мало фигур. По согласию — «Предложить ничью».',
              'По сети обе машины проверяют каждый ход; цвет приглашающего — из «Я играю» (есть «Случайно»).',
              'Часов нет: по сети действует правило 7 дней. «Копировать ходы» — запись партии в буфер.'],
             'o21-chess.png')


if __name__ == '__main__':
    main()
