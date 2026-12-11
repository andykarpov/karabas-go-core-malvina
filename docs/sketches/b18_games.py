#!/usr/bin/env python3
"""Б1.8 sketch for approval: «Сапёр», «Косынка», «Пятнашки» (three programs; list approved 2026-12-11), in the approved
look (o6_desk.py's desktop, toolkit B):
    b18-games.png  A: Сапёр, «Любитель» 16 x 16 in play; B: Сапёр, a mine hit (Новичок), the menu «Игра»;
                   C: Сапёр «Свой размер» and «Рекорды»; D: Косынка in play, three cards carried;
                   E: Косынка solved, the menu «Игра»; F: Пятнашки 4 x 4 in play;
                   G: Пятнашки 3 x 3 solved, a record; H: the icons, two variants each
    python3 docs/sketches/b18_games.py  ->  docs/sketches/b18-games.png
No new OS-API: the fields are drawn by the program (mv_fill, mv_text, its own images), sounds by mv_beep / the system's
sounds, the records in /disk/System/Settings/games.cfg."""
import os
import sys
import random
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD        # noqa: E402
import o4_frame as FR       # noqa: E402
import o4_toolkit as TK     # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_desk as DK        # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
DIM = (100, 106, 116)
MENUS = ('Игра', 'Справка')
DJ = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
DJB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'


_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    """o4_frame.window writes sample lines into a window: not in these"""
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample


def rtext(b, font, px, rx, y, s, col):
    FR.text(b, font, px, rx - FR.width(font, px, s), y, s, col)


def ctext(b, font, px, cx, y, s, col):
    FR.text(b, font, px, cx - FR.width(font, px, s) // 2, y, s, col)


def paste(b, im, x, y):
    """an RGBA picture over the screen (premultiplied by its alpha)"""
    a = np.asarray(im.convert('RGBA')).astype(np.int32)
    h, w = a.shape[:2]
    al = a[..., 3:4]
    b[y:y + h, x:x + w] = (b[y:y + h, x:x + w] * (255 - al) + a[..., :3] * al) // 255


def pic(n, draw, S=8):
    """an n x n RGBA picture drawn 8x larger by draw(d, P) and reduced"""
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    draw(d, lambda *v: [c * S for c in v], S)
    return im.resize((n, n), Image.LANCZOS)


# ------------------------------------------------------------------ the pictures (the programs get them as tables)
def mine(n=16):
    def f(d, P, S):
        for k in range(8):
            a = k * np.pi / 4
            d.line(P(8 + 2.5 * np.cos(a), 8 + 2.5 * np.sin(a), 8 + 7 * np.cos(a), 8 + 7 * np.sin(a)), fill=(20, 22, 26, 255), width=int(1.3 * S))
        d.ellipse(P(3, 3, 13, 13), fill=(30, 32, 38, 255))
        d.ellipse(P(5, 5, 8, 8), fill=(235, 238, 242, 255))
    return pic(n, f)


def flag(n=16):
    def f(d, P, S):
        d.rectangle(P(7.2, 2.5, 8.4, 12.5), fill=(40, 42, 48, 255))
        d.polygon(P(8.4, 2.5, 14, 5.2, 8.4, 8), fill=(214, 44, 40, 255))
        d.rectangle(P(4, 12.5, 12, 14), fill=(40, 42, 48, 255))
    return pic(n, f)


def cross(n=16):
    def f(d, P, S):
        d.line(P(3, 3, 13, 13), fill=(214, 44, 40, 255), width=int(1.6 * S))
        d.line(P(13, 3, 3, 13), fill=(214, 44, 40, 255), width=int(1.6 * S))
    return pic(n, f)


def clock(n=16):
    def f(d, P, S):
        d.ellipse(P(2, 2, 14, 14), outline=(60, 66, 76, 255), width=int(1.4 * S))
        d.line(P(8, 8, 8, 4.5), fill=(60, 66, 76, 255), width=int(1.3 * S))
        d.line(P(8, 8, 10.8, 9.6), fill=(60, 66, 76, 255), width=int(1.3 * S))
    return pic(n, f)


NUMC = {1: (40, 80, 200), 2: (30, 130, 50), 3: (200, 40, 40), 4: (30, 40, 130), 5: (130, 50, 30), 6: (20, 130, 130),
        7: (30, 30, 30), 8: (120, 120, 120)}
CELL = 24
CLOSED_T, CLOSED_B = (214, 222, 236), (182, 194, 214)
OPEN = (240, 242, 245)


def counter(b, x, y, icon, s, w=72):
    TK.rect(b, x, y, w, 28, WHITE)
    TK.frame(b, x, y, w, 28, LINE, cut=False)
    paste(b, icon, x + 6, y + 6)
    FR.text(b, B, 16, x + 28, y + 21, s, TXT)


def mines_field(b, x, y, cols, rows, opened, flags, mines=(), hit=None, wrong=(), hover=None):
    """opened: {(c, r): n}; flags: set; mines shown after a loss"""
    TK.rect(b, x - 1, y - 1, cols * CELL + 2, rows * CELL + 2, LINE)
    for r in range(rows):
        for c in range(cols):
            cx, cy = x + c * CELL, y + r * CELL
            if (c, r) in opened or ((c, r) in mines and (c, r) not in flags):
                col = (232, 80, 70) if (c, r) == hit else OPEN
                TK.rect(b, cx, cy, CELL, CELL, (210, 214, 222))
                TK.rect(b, cx + 1, cy + 1, CELL - 1, CELL - 1, col)
                n = opened.get((c, r), 0)
                if (c, r) in mines:
                    paste(b, mine(), cx + 4, cy + 4)
                elif n:
                    ctext(b, B, 15, cx + CELL // 2, cy + 18, str(n), NUMC[n])
            else:
                top, bot = ((232, 238, 248), (200, 212, 232)) if (c, r) == hover else (CLOSED_T, CLOSED_B)
                DK.gradv(b, cx + 1, cy + 1, CELL - 2, CELL - 2, top, bot)
                TK.rect(b, cx, cy, CELL, 1, (246, 248, 252))
                TK.rect(b, cx, cy, 1, CELL, (246, 248, 252))
                TK.rect(b, cx, cy + CELL - 1, CELL, 1, (150, 160, 178))
                TK.rect(b, cx + CELL - 1, cy, 1, CELL, (150, 160, 178))
                if (c, r) in flags:
                    paste(b, flag(), cx + 4, cy + 4)
                    if (c, r) in wrong:
                        paste(b, cross(), cx + 4, cy + 4)


def make_board(cols, rows, n, seed, safe):
    rnd = random.Random(seed)
    cells = [(c, r) for r in range(rows) for c in range(cols) if abs(c - safe[0]) > 1 or abs(r - safe[1]) > 1]
    mines = set(rnd.sample(cells, n))
    num = {(c, r): sum((c + dc, r + dr) in mines for dc in (-1, 0, 1) for dr in (-1, 0, 1))
           for r in range(rows) for c in range(cols)}
    return mines, num


def flood(cols, rows, mines, num, start):
    seen, st = {}, [start]
    while st:
        p = st.pop()
        if p in seen or p in mines:
            continue
        seen[p] = num[p]
        if num[p] == 0:
            for dc in (-1, 0, 1):
                for dr in (-1, 0, 1):
                    q = (p[0] + dc, p[1] + dr)
                    if 0 <= q[0] < cols and 0 <= q[1] < rows:
                        st.append(q)
    return seen


def mines_win(b, x, y, cols, rows, title_level, left, time, **kw):
    w = cols * CELL + 28
    h = rows * CELL + 25 + 52 + 14 + 24
    cx, cy, cw, ch = OD.win(b, x, y, max(w, 300), h, 'Сапёр', True, ('min', 'close'))
    counter(b, cx + 12, cy + 12, mine(), str(left))
    TK.button(b, cx + cw // 2 - 40, cy + 13, 80, 'Новая', 'normal', False)
    counter(b, cx + cw - 12 - 72, cy + 12, clock(), time)
    fx = cx + (cw - cols * CELL) // 2
    mines_field(b, fx, cy + 52, cols, rows, **kw)
    OD.status(b, cx, cy + ch - 24, cw, title_level)
    return cx, cy, cw, ch


def desk_for(prog, running):
    b = OD.desk(prog, MENUS)
    OD.dock(b, ['files', 'term', 'settings'], running)
    return b


def cell_a():
    b = desk_for('Сапёр', ['files', 'term', 'mines'])
    cols, rows = 16, 16
    mines, num = make_board(cols, rows, 40, 7, (5, 6))
    op = flood(cols, rows, mines, num, (5, 6))
    for p in ((9, 3), (10, 3), (2, 12), (12, 11), (13, 11)):
        if p not in mines:
            op[p] = num[p]
    # flags on the mines next to the opened area
    fl = set()
    for (c, r) in list(op):
        for dc in (-1, 0, 1):
            for dr in (-1, 0, 1):
                q = (c + dc, r + dr)
                if q in mines and len(fl) < 9:
                    fl.add(q)
    mines_win(b, 180, 36, cols, rows, '«Любитель» 16 × 16, 40 мин · лучшее время 2:31', 40 - len(fl), '1:07',
              opened=op, flags=fl, hover=(11, 8))
    OD.topbar(b, 'Сапёр', MENUS)
    return b


def cell_b():
    b = desk_for('Сапёр', ['files', 'term', 'mines'])
    cols, rows = 9, 9
    mines, num = make_board(cols, rows, 10, 3, (2, 2))
    op = flood(cols, rows, mines, num, (2, 2))
    fl = set(list(sorted(mines))[:3])
    wrong_flag = next(p for p in sorted(num) if p not in mines and p not in op)
    fl.add(wrong_flag)
    hit = sorted(mines)[-1]
    mines_win(b, 250, 90, cols, rows, 'Подорвались за 0:23 · F2 — новая игра', 10 - len(fl), '0:23',
              opened=op, flags=fl, mines=mines, hit=hit, wrong={wrong_flag})
    OD.menu(b, 50, 24, [('Новая', 'F2', 'normal'), None, ('Новичок: 9 × 9, 10 мин', '', 'checked'),
                        ('Любитель: 16 × 16, 40 мин', '', 'hover'), ('Профи: 30 × 16, 99 мин', '', 'normal'),
                        ('Свой размер…', '', 'normal'), None, ('Рекорды…', '', 'normal'), ('Звук', '', 'checked'), None,
                        ('Закрыть', 'Ctrl+W', 'normal')], w=250)
    OD.topbar(b, 'Сапёр', MENUS, open_menu='Игра')
    return b


def cell_c():
    b = desk_for('Сапёр', ['files', 'term', 'mines'])
    cols, rows = 9, 9
    mines, num = make_board(cols, rows, 10, 5, (4, 4))
    mines_win(b, 40, 50, cols, rows, '«Новичок» 9 × 9, 10 мин', 10, '0:00', opened={}, flags=set())
    # «Свой размер»
    x, y, w, h = 320, 60, 300, 200
    FR.shadow(b, (x, y, w, h))
    FR.window(b, DK.STB, x, y, w, h, 'Свой размер', True, buttons=('close',))
    TK.rect(b, x + 1, y + 25, w - 2, h - 26, PAGE)
    for k, (s, v, hint) in enumerate((('Ширина:', '24', '9 … 30'), ('Высота:', '20', '9 … 24'), ('Мин:', '90', '10 … 450'))):
        TK.label(b, x + 18, y + 60 + 34 * k, s)
        OD.spin(b, x + 100, y + 43 + 34 * k, 70, v)
        FR.text(b, R, 12, x + 182, y + 59 + 34 * k, hint, OFF)
    TK.button(b, x + w - 210, y + h - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, x + w - 108, y + h - 40, 96, 'Играть', 'normal', False, default=True)
    # «Рекорды»
    x, y, w, h = 300, 300, 330, 190
    FR.shadow(b, (x, y, w, h))
    FR.window(b, DK.STB, x, y, w, h, 'Рекорды', False, buttons=('close',))
    TK.rect(b, x + 1, y + 25, w - 2, h - 26, PAGE)
    rows_ = (('Новичок', '0:41', '9 декабря'), ('Любитель', '2:31', '10 декабря'), ('Профи', '—', ''),
             ('Свой 24 × 20, 90', '6:02', '11 декабря'))
    for k, (s, t, d) in enumerate(rows_):
        FR.text(b, R, 13, x + 18, y + 56 + 24 * k, s, TXT)
        FR.text(b, B, 13, x + 170, y + 56 + 24 * k, t, TXT)
        FR.text(b, R, 12, x + 220, y + 56 + 24 * k, d, DIM)
    TK.button(b, x + 16, y + h - 40, 100, 'Сбросить', 'normal', False)
    TK.button(b, x + w - 108, y + h - 40, 92, 'Закрыть', 'normal', False, default=True)
    OD.topbar(b, 'Сапёр', MENUS)
    return b


# ------------------------------------------------------------------ Косынка
CW_, CH_ = 72, 108
# the faces: «Атласная» колода, Дмитрий Фомин, Wikimedia Commons, CC0 1.0 (2014); rendered to 72 x 108 by rsvg-convert
CARDS = os.path.join(HERE, 'b18_cards')
RANK_EN = ['ace', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'jack', 'queen', 'king']
SUIT_EN = {'♠': 'spades', '♥': 'hearts', '♦': 'diamonds', '♣': 'clubs'}
FELT = (36, 104, 80)
FELT_D = (28, 84, 64)
RANKS = ['Т', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'В', 'Д', 'К']
SUITS = '♠♥♦♣'
RED = (196, 36, 40)
BLACK = (26, 28, 34)


def suit_img(s, px, col):
    f = ImageFont.truetype(DJ, px * 4)
    im = Image.new('RGBA', (px * 5, px * 5), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    bb = d.textbbox((0, 0), s, font=f)
    d.text(((px * 5 - (bb[2] - bb[0])) // 2 - bb[0], (px * 5 - (bb[3] - bb[1])) // 2 - bb[1]), s, font=f, fill=col + (255,))
    return im.resize((px + px // 4, px + px // 4), Image.LANCZOS)


def card_shape(b, x, y, fill, line):
    TK.rect(b, x + 2, y, CW_ - 4, CH_, fill)
    TK.rect(b, x, y + 2, CW_, CH_ - 4, fill)
    TK.rect(b, x + 1, y + 1, CW_ - 2, CH_ - 2, fill)
    TK.rect(b, x + 2, y, CW_ - 4, 1, line)
    TK.rect(b, x + 2, y + CH_ - 1, CW_ - 4, 1, line)
    TK.rect(b, x, y + 2, 1, CH_ - 4, line)
    TK.rect(b, x + CW_ - 1, y + 2, 1, CH_ - 4, line)
    for (px, py) in ((x + 1, y + 1), (x + CW_ - 2, y + 1), (x + 1, y + CH_ - 2), (x + CW_ - 2, y + CH_ - 2)):
        TK.rect(b, px, py, 1, 1, line)


def card(b, x, y, rank, suit, up=True, sel=False):
    if not up:
        card_shape(b, x, y, (54, 84, 140), (24, 36, 64))
        TK.rect(b, x + 4, y + 4, CW_ - 8, CH_ - 8, (70, 104, 166))
        for k in range(-CH_, CW_, 8):      # a lattice
            for t in range(0, CH_ - 10):
                xx = x + 5 + k + t
                if x + 5 <= xx < x + CW_ - 5:
                    b[y + 5 + t, xx] = (b[y + 5 + t, xx] * 0.6 + np.array((140, 170, 220)) * 0.4)
                xx = x + CW_ - 6 - k - t
                if x + 5 <= xx < x + CW_ - 5:
                    b[y + 5 + t, xx] = (b[y + 5 + t, xx] * 0.6 + np.array((140, 170, 220)) * 0.4)
        FR.put(b, DK.small(DK.icon('logo'), 20), x + CW_ // 2 - 10, y + CH_ // 2 - 10)
        return
    f = os.path.join(CARDS, '%s_of_%s.png' % (RANK_EN[rank], SUIT_EN[suit]))
    if os.path.exists(f):
        paste(b, Image.open(f), x, y)
        if sel:
            TK.frame(b, x, y, CW_, CH_, ACC)
        return
    col = RED if suit in '♥♦' else BLACK
    card_shape(b, x, y, (255, 255, 255) if not sel else (228, 238, 255), (120, 128, 140) if not sel else ACC)
    s = RANKS[rank]
    FR.text(b, B, 15, x + 5, y + 17, s, col)
    paste(b, suit_img(suit, 11, col), x + 5 + (FR.width(B, 15, s) - 13) // 2, y + 21)
    big = suit_img(suit, 26, col) if rank < 10 else suit_img(suit, 22, col)
    if rank >= 10:
        FR.text(b, B, 28, x + CW_ // 2 - FR.width(B, 28, s) // 2 + 4, y + 62, s, col)
        paste(b, suit_img(suit, 14, col), x + CW_ - 22, y + CH_ - 24)
    else:
        paste(b, big, x + CW_ // 2 - big.width // 2 + 4, y + CH_ // 2 - big.height // 2 + 6)


def slot(b, x, y, mark=None):
    card_shape(b, x, y, FELT_D, (70, 140, 110))
    if mark:
        im = suit_img(mark, 24, (70, 140, 110))
        paste(b, im, x + CW_ // 2 - im.width // 2, y + CH_ // 2 - im.height // 2)


def card_shadow(b, x, y, w, h):
    FR.shadow(b, (x, y, w, h))


def table_win(b, title_status, carry=False, solved=False, open_menu=False):
    x, y, w, h = 90, 28, 620, 540
    cx, cy, cw, ch = OD.win(b, x, y, w, h, 'Косынка', True, ('min', 'max', 'close'))
    TK.rect(b, cx, cy, cw, ch - 24, FELT)
    gap = (cw - 7 * CW_) // 8
    X = [cx + gap + k * (CW_ + gap) for k in range(7)]
    top = cy + 12
    if solved:
        for k, s in enumerate(SUITS):
            card(b, X[3 + k], top, 12, s)
        slot(b, X[0], top)
        slot(b, X[1], top)
        msg = 'Пасьянс сошёлся!'
        bx, by, bw, bh = cx + cw // 2 - 150, cy + 170, 300, 120
        FR.shadow(b, (bx, by, bw, bh))
        TK.rect(b, bx, by, bw, bh, WHITE)
        TK.frame(b, bx, by, bw, bh, LINE, cut=False)
        ctext(b, B, 18, bx + bw // 2, by + 34, msg, TXT)
        ctext(b, R, 13, bx + bw // 2, by + 58, '112 ходов · 4:31 · лучшее время 3:58', DIM)
        TK.button(b, bx + bw // 2 - 60, by + bh - 40, 120, 'Новая игра', 'normal', False, default=True)
    else:
        card(b, X[0], top, 0, '♠', up=False)
        card(b, X[1], top, 6, '♦')
        card(b, X[1] + 16, top, 9, '♣')
        card(b, X[1] + 32, top, 4, '♥')
        card(b, X[3], top, 2, '♠')
        card(b, X[4], top, 0, '♥')
        slot(b, X[5], top, '♦')
        slot(b, X[6], top, '♣')
        cols = [
            [(12, '♥', 1)],
            [(0, '', 0), (11, '♠', 1), (10, '♥', 1)],
            [(0, '', 0), (0, '', 0), (8, '♣', 1)],
            [(0, '', 0), (0, '', 0), (0, '', 0), (7, '♥', 1), (6, '♣', 1), (5, '♦', 1)],
            [(0, '', 0), (0, '', 0), (0, '', 0), (9, '♦', 1)],
            [(0, '', 0), (0, '', 0), (0, '', 0), (0, '', 0), (0, '', 0), (12, '♣', 1), (11, '♦', 1)],
            [(0, '', 0), (0, '', 0), (0, '', 0), (0, '', 0), (0, '', 0), (0, '', 0), (10, '♠', 1)],
        ]
        if carry:
            cols[3] = cols[3][:2] + [(2, '♣', 1)]   # its top card turned
        ty = top + CH_ + 14
        for k, st in enumerate(cols):
            yy = ty
            for (r, s, up) in st:
                card(b, X[k], yy, r, s or '♠', up=bool(up))
                yy += 24 if up else 8
        if carry:   # 8♥ 7♣ 6♦ carried onto 9♣? no: onto the black 9 (column 2) - the target lit
            tx, tyy = X[2], ty + 16
            TK.frame(b, tx - 2, tyy - 2, CW_ + 4, CH_ + 4, (250, 210, 90), cut=False)
            TK.frame(b, tx - 3, tyy - 3, CW_ + 6, CH_ + 6, (250, 210, 90), cut=False)
            mx, my = X[2] + 30, ty + 70
            card_shadow(b, mx, my, CW_, CH_ + 48)
            for i, (r, s) in enumerate(((7, '♥'), (6, '♣'), (5, '♦'))):
                card(b, mx, my + 24 * i, r, s)
            cursor_at(b, mx + 24, my + 10)
    OD.status(b, cx, cy + ch - 24, cw, title_status)
    return cx, cy, cw, ch


def cursor_at(b, x, y):
    import o4_cursor as CU
    s = CU.sprite(CU.arrow, (255, 255, 255), (0, 0, 0)).astype(np.int32)
    al = s[..., 3:4]
    b[y:y + 32, x:x + 32] = (b[y:y + 32, x:x + 32] * (255 - al) + s[..., :3] * al) // 255


def cell_d():
    b = desk_for('Косынка', ['files', 'term', 'cards'])
    table_win(b, 'Сдача по одной · ходов 47 · 2:14', carry=True)
    OD.topbar(b, 'Косынка', MENUS)
    return b


def cell_e():
    b = desk_for('Косынка', ['files', 'term', 'cards'])
    table_win(b, 'Сдача по три · ходов 112 · 4:31', solved=True)
    OD.menu(b, 50, 24, [('Новая', 'F2', 'normal'), ('Отменить ход', 'Ctrl+Z', 'normal'), None,
                        ('Сдавать по одной', '', 'hover'), ('Сдавать по три', '', 'checked'), None,
                        ('Рекорды…', '', 'normal'), ('Звук', '', 'checked'), None, ('Закрыть', 'Ctrl+W', 'normal')], w=230)
    OD.topbar(b, 'Косынка', MENUS, open_menu='Игра')
    return b


# ------------------------------------------------------------------ Пятнашки
def tile(b, x, y, s, n, v, home):
    top, bot = ((255, 255, 255), (222, 228, 238)) if not home else ((214, 228, 250), (176, 198, 236))
    TK.box(b, x, y, s, s, top, bot, True)
    TK.frame(b, x, y, s, s, (120, 132, 152) if not home else ACC_L)
    ctext(b, B, 26 if n <= 4 else 20 if n == 5 else 32, x + s // 2, y + s // 2 + (10 if n <= 4 else 8), str(v), TXT if not home else ACC)


def fifteen_win(b, x, y, n, order, status, solved=False):
    s = {3: 88, 4: 72, 5: 60}[n]
    gap = 4
    fw = n * s + (n + 1) * gap
    w = fw + 32
    h = fw + 25 + 16 + 44 + 24
    cx, cy, cw, ch = OD.win(b, x, y, w, h, 'Пятнашки', True, ('min', 'close'))
    FR.text(b, R, 13, cx + 16, cy + 26, 'Ходы: %s' % status[0], TXT)
    paste(b, clock(), cx + cw // 2 - 26, cy + 14)
    FR.text(b, R, 13, cx + cw // 2 - 6, cy + 26, status[1], TXT)
    TK.button(b, cx + cw - 16 - 76, cy + 8, 76, 'Новая', 'normal', False)
    fx, fy = cx + 16, cy + 44
    TK.rect(b, fx, fy, fw, fw, (196, 204, 218))
    TK.frame(b, fx, fy, fw, fw, LINE, cut=False)
    for i, v in enumerate(order):
        if not v:
            continue
        c, r = i % n, i // n
        tile(b, fx + gap + c * (s + gap), fy + gap + r * (s + gap), s, n, v, v == i + 1)
    OD.status(b, cx, cy + ch - 24, cw, status[2])
    return cx, cy, cw, ch, fx, fy, s, gap


def cell_f():
    b = desk_for('Пятнашки', ['files', 'term', 'fifteen'])
    order = [1, 2, 3, 4, 5, 6, 12, 7, 9, 10, 0, 8, 13, 14, 11, 15]
    cx, cy, cw, ch, fx, fy, s, gap = fifteen_win(b, 220, 50, 4, order, ('37', '1:12', '4 × 4 · лучшее: 58 ходов, 1:40'))
    cursor_at(b, fx + gap + 2 * (s + gap) + 30, fy + gap + 1 * (s + gap) + 40)
    OD.topbar(b, 'Пятнашки', MENUS)
    return b


def cell_g():
    b = desk_for('Пятнашки', ['files', 'term', 'fifteen'])
    order = [1, 2, 3, 4, 5, 6, 7, 8, 0]
    fifteen_win(b, 90, 60, 3, order, ('21', '0:18', 'Собрано! 21 ход, 0:18 — новый рекорд 3 × 3'), solved=True)
    OD.menu(b, 50, 24, [('Новая', 'F2', 'normal'), None, ('3 × 3', '', 'normal'), ('4 × 4', '', 'checked'),
                        ('5 × 5', '', 'hover'), None, ('Рекорды…', '', 'normal'), ('Звук', '', 'checked'), None,
                        ('Закрыть', 'Ctrl+W', 'normal')], w=200)
    OD.topbar(b, 'Пятнашки', MENUS, open_menu='Игра')
    return b


# ------------------------------------------------------------------ the icons
def game_icon(kind, var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    if kind == 'mines' and var == 'A':     # a mine
        for k in range(8):
            a = k * np.pi / 4
            d.line(P(16 + 6 * np.cos(a), 17 + 6 * np.sin(a), 16 + 13.5 * np.cos(a), 17 + 13.5 * np.sin(a)), fill=OL, width=int(2.6 * S))
        d.ellipse(P(6, 7, 26, 27), fill=(36, 40, 48, 255), outline=OL, width=S)
        d.ellipse(P(10, 11, 16, 17), fill=(230, 234, 240, 255))
    elif kind == 'mines':                  # cells, a flag on one
        for r in range(3):
            for c in range(3):
                x, y = 2 + c * 9.5, 2 + r * 9.5
                op = (c + r) % 3 == 0
                d.rectangle(P(x, y, x + 9, y + 9), fill=(240, 242, 245, 255) if op else (190, 202, 222, 255), outline=(120, 130, 150, 255), width=S // 2)
        d.text((P(5.2, 2.6)[0], P(5.2, 2.6)[1]), '1', font=ImageFont.truetype(DJB, 8 * S), fill=(40, 80, 200, 255))
        d.text((P(24.2, 21.6)[0], P(24.2, 21.6)[1]), '2', font=ImageFont.truetype(DJB, 8 * S), fill=(30, 130, 50, 255))
        d.rectangle(P(15.2, 13, 16.4, 27), fill=OL)
        d.polygon(P(16.4, 13, 24, 16.5, 16.4, 20), fill=(214, 44, 40, 255))
        d.rectangle(P(12, 26, 20, 27.5), fill=OL)
    elif kind == 'cards':                  # two cards fanned
        for (ang, dx, face) in ((-14, -3, False), (10, 4, True)):
            c = Image.new('RGBA', (20 * S, 28 * S), (0, 0, 0, 0))
            cd = ImageDraw.Draw(c)
            if face:
                cd.rounded_rectangle([0, 0, 20 * S - 1, 28 * S - 1], radius=2 * S, fill=(255, 255, 255, 255), outline=OL, width=S)
                s, col = ('♥', (196, 36, 40, 255)) if var == 'A' else ('♠', (26, 28, 34, 255))
                cd.text((3 * S, 1 * S), 'Т', font=ImageFont.truetype(DJB, 7 * S), fill=col)
                cd.text((5 * S, 9 * S), s, font=ImageFont.truetype(DJ, 13 * S), fill=col)
            else:
                cd.rounded_rectangle([0, 0, 20 * S - 1, 28 * S - 1], radius=2 * S, fill=(70, 104, 166, 255), outline=OL, width=S)
                cd.rounded_rectangle([3 * S, 3 * S, 17 * S, 25 * S], radius=S, outline=(160, 186, 230, 255), width=S)
            c = c.rotate(-ang, resample=Image.BICUBIC, expand=True)
            im.alpha_composite(c, (int((16 + dx) * S - c.width / 2), int(16.5 * S - c.height / 2)))
    else:                                  # fifteen: tiles
        m = 3 if var == 'A' else 2
        s = (28 - (m - 1) * 1.5) / m
        nums = ['1', '2', '3', '4', '5', '6', '7', '8', ''] if m == 3 else ['1', '5', '', '4']
        for i, t in enumerate(nums):
            if not t:
                continue
            c, r = i % m, i // m
            x, y = 2 + c * (s + 1.5), 2 + r * (s + 1.5)
            home = (m == 3 and t == str(i + 1))
            d.rounded_rectangle(P(x, y, x + s, y + s), radius=1.5 * S, fill=(214, 228, 250, 255) if home else (255, 255, 255, 255), outline=(60, 90, 140, 255), width=int(0.9 * S))
            f = ImageFont.truetype(DJB, int((6.5 if m == 3 else 10) * S))
            bb = d.textbbox((0, 0), t, font=f)
            d.text((P(x + s / 2)[0] - (bb[2] - bb[0]) / 2 - bb[0], P(y + s / 2)[0] - (bb[3] - bb[1]) / 2 - bb[1]), t, font=f, fill=(60, 90, 140, 255))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


_prog_icon = OD.prog_icon


def _prog_icon_games(kind, n):
    if kind in ('mines', 'cards', 'fifteen'):
        return game_icon(kind, 'A', n)
    return _prog_icon(kind, n)


OD.prog_icon = _prog_icon_games


def cell_h():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 90, 70, 620, 360, 'Значки игр', True, ('close',))
    names = {'mines': 'Сапёр', 'cards': 'Косынка', 'fifteen': 'Пятнашки'}
    for k, kind in enumerate(('mines', 'cards', 'fifteen')):
        y = cy + 20 + k * 104
        FR.text(b, B, 13, cx + 20, y + 30, names[kind], TXT)
        for j, var in enumerate('AB'):
            x = cx + 130 + j * 230
            DS.put(b, game_icon(kind, var, 48), x, y)
            DS.put(b, game_icon(kind, var, 24), x + 60, y + 12)
            DS.put(b, game_icon(kind, var, 16), x + 92, y + 16)
            FR.text(b, R, 12, x + 120, y + 30, var, TXT)
    return b


def main():
    OD.sheet('Б1.8: «Сапёр», «Косынка», «Пятнашки» (800×600, 1:1)',
             [('A: Сапёр, «Любитель» 16×16: флажки, цифры, мины и время', cell_a()),
              ('B: Сапёр, подорвались (Новичок); меню «Игра»', cell_b()),
              ('C: Сапёр: «Свой размер», «Рекорды»', cell_c()),
              ('D: Косынка: три карты переносятся, место подсвечено', cell_d()),
              ('E: Косынка: пасьянс сошёлся; меню «Игра»', cell_e()),
              ('F: Пятнашки 4×4: фишки на своих местах голубые', cell_f()),
              ('G: Пятнашки 3×3 собраны, рекорд; меню «Игра»', cell_g()),
              ('H: значки, по два варианта (A стоит в Dock на кадрах)', cell_h())],
             ['Три программы: /disk/Programs/Mines.mvx «Сапёр», Solitaire.mvx «Косынка», Fifteen.mvx «Пятнашки»; у каждой меню «Игра» и «Справка» (О программе).',
              'Сапёр: левая кнопка — открыть, правая — флажок, по открытой цифре с нужным числом флажков — открыть соседей; первый ход всегда безопасен;',
              '    клавиатура: стрелки, пробел — открыть, F — флажок. Поле: клетка 24 px; Профи 30×16 = окно 748×522. Подрыв: все мины видны, ошибочные флажки зачёркнуты.',
              'Косынка: «Атласная» колода Д. Фомина (Commons, CC0; по колоде Шарлеманя 1862 г.), карты 72×108; рубашка своя, с цветком Malvina; перенос мышью, двойной щелчок — в дом;',
              '    щелчок по колоде — сдать 1 или 3; Ctrl+Z без предела; когда все карты открыты — доигрывает сама. Окно меняет размер: карты в середине стола.',
              'Пятнашки: 3×3 / 4×4 / 5×5; щелчок по фишке в ряду или столбце с пустым местом — сдвиг (и нескольких сразу), стрелки — фишка к пустому месту;',
              '    перемешивание случайными ходами от собранного (всегда решаемо). Фишки на своих местах — голубые.',
              'Общее: F2 — новая игра; рекорды (лучшее время / ходы по уровням) и настройки — /disk/System/Settings/games.cfg; звуки — системные, «Звук» в меню.',
              'Новое OS-API не нужно.'],
             'b18-games.png')


def c_table(name, im, comment):
    a = np.asarray(im.convert('RGBA')).astype(np.int32)
    a = (a + 8) // 17                                           # 0..255 -> 0..15, rounded
    v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    h, w = v.shape
    out = ['/* %s */' % comment, 'static const uint16_t %s[%d * %d] = {' % (name, w, h)]
    out += ['\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',' for r in range(h)]
    out.append('};')
    return out


def emit(kind):
    """the program's pictures, committed: icon.png (MVX2), the About box's 48 x 48 and the small ones (ARGB4444)"""
    gen = '/* generated by docs/sketches/b18_games.py --emit %s (the approved sketch b18-games.png): do not edit. ARGB4444. */' % kind
    if kind == 'mines':
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'mines')
        im = game_icon('mines', 'A', 48)
        im.save(os.path.join(app, 'icon.png'))
        out = [gen] + c_table('icon48', im, 'the icon (A, chosen 2026-12-11)')
        for name, pic_ in (('pic_mine', mine()), ('pic_flag', flag()), ('pic_cross', cross()), ('pic_clock', clock())):
            out += c_table(name, DS.to4444(pic_), name[4:] + ', 16 x 16')
        open(os.path.join(app, 'minepics.h'), 'w').write('\n'.join(out) + '\n')
    if kind == 'cards':
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'cards')
        os.makedirs(app, exist_ok=True)
        im = game_icon('cards', 'A', 48)
        im.save(os.path.join(app, 'icon.png'))
        out = [gen] + c_table('icon48', im, 'the icon (A, chosen 2026-12-11)')
        open(os.path.join(app, 'cardpics.h'), 'w').write('\n'.join(out) + '\n')
        # the own back and the empty places (an empty one, the homes' ♠ ♥ ♦ ♣) on magenta: the corners stay it
        # (sdk/tools/mkdeck.py: magenta = the colour key, the faces of b18_cards/ beside them)
        b = np.zeros((CH_, CW_ * 6, 3), np.int32)
        b[...] = (255, 0, 255)
        card(b, 0, 0, 0, '♠', up=False)
        slot(b, CW_, 0)
        for k, sm in enumerate(SUITS):
            slot(b, CW_ * (2 + k), 0, sm)
        Image.fromarray(b.astype(np.uint8), 'RGB').save(os.path.join(app, 'deckart.png'))
    if kind == 'fifteen':
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'fifteen')
        os.makedirs(app, exist_ok=True)
        im = game_icon('fifteen', 'A', 48)
        im.save(os.path.join(app, 'icon.png'))
        out = [gen] + c_table('icon48', im, 'the icon (A, chosen 2026-12-11)')
        out += c_table('pic_clock', DS.to4444(clock()), 'clock, 16 x 16')
        open(os.path.join(app, 'fifpics.h'), 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--emit']:
        emit(sys.argv[2])
    else:
        main()
