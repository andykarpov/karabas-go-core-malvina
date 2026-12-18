#!/usr/bin/env python3
"""О21.0 sketch for approval: games with an opponent (decisions 2026-12-17: HTTP polling of karabas.uk, an invitation
code and games by correspondence, start with «Морской бой» and «Дурак"), in the approved look (b18_games.py):
    o21-games.png  A: «Новая игра» (the common dialog: who plays); B: Морской бой, placing the ships;
                   C: Морской бой against a network opponent, a ship sunk; D: «Пригласить» and «Войти по коду»;
                   E: «Мои партии» (correspondence games of all games); F: Морской бой at this computer: the curtain;
                   G: Дурак against the computer, the player defends; H: Дурак lost to a network opponent, menu «Игра»;
                   I: the icons, two variants each
    python3 docs/sketches/o21_games.py  ->  docs/sketches/o21-games.png"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import b18_games as G       # noqa: E402  (its pictures, cards, helpers; it patches FR.text and OD.prog_icon)
import o6_desk as OD        # noqa: E402
import o4_frame as FR       # noqa: E402
import o4_toolkit as TK     # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_desk as DK        # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
WHITE, DIM = G.WHITE, G.DIM
MENUS = ('Игра', 'Справка')
ctext, rtext, paste = G.ctext, G.rtext, G.paste

SEA = (220, 236, 248)
SEA_L = (178, 204, 228)
SHIP = (92, 108, 136)
SHIP_D = (60, 70, 90)
HIT = (206, 46, 40)
GREEN = (40, 150, 70)
LET = 'АБВГДЕЖЗИК'


# ------------------------------------------------------------------ the icons
def game_icon(kind, var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    if kind == 'ships' and var == 'A':     # a grid of sea, a ship, a hit
        d.rounded_rectangle(P(2, 2, 30, 30), radius=3 * S, fill=SEA + (255,), outline=(60, 90, 140, 255), width=S)
        for k in range(1, 4):
            d.line(P(2 + 7 * k, 3, 2 + 7 * k, 29), fill=SEA_L + (255,), width=S // 2)
            d.line(P(3, 2 + 7 * k, 29, 2 + 7 * k), fill=SEA_L + (255,), width=S // 2)
        d.rounded_rectangle(P(4, 18, 22, 25), radius=3 * S, fill=SHIP + (255,), outline=OL, width=S)
        d.line(P(17.5, 18.5, 22, 24.5), fill=HIT + (255,), width=2 * S)
        d.line(P(22, 18.5, 17.5, 24.5), fill=HIT + (255,), width=2 * S)
        d.ellipse(P(21, 7, 26, 12), fill=(60, 90, 140, 255))
    elif kind == 'ships':                  # a ship on waves
        d.polygon(P(3, 17, 29, 17, 25, 24, 7, 24), fill=SHIP + (255,), outline=OL)
        d.rectangle(P(11, 11, 20, 17), fill=(140, 156, 182, 255), outline=OL, width=S)
        d.rectangle(P(15, 5, 16.5, 11), fill=OL)
        for k in range(4):
            d.arc(P(1 + 8 * k, 24, 9 + 8 * k, 30), 0, 180, fill=(60, 120, 200, 255), width=int(1.6 * S))
    else:                                  # durak: three cards fanned, the trump on top
        cards = ((-22, -5, 'back'), (0, 0, 'back'), (20, 5, 'face')) if var == 'A' else ((-16, -4, 'face6'), (14, 4, 'face'))
        for (ang, dx, face) in cards:
            c = Image.new('RGBA', (19 * S, 27 * S), (0, 0, 0, 0))
            cd = ImageDraw.Draw(c)
            if face.startswith('face'):
                cd.rounded_rectangle([0, 0, 19 * S - 1, 27 * S - 1], radius=2 * S, fill=(255, 255, 255, 255), outline=OL, width=S)
                t, s, col = ('Т', '♦', (196, 36, 40, 255)) if face == 'face' else ('6', '♣', (26, 28, 34, 255))
                cd.text((3 * S, 1 * S), t, font=ImageFont.truetype(G.DJB, 7 * S), fill=col)
                cd.text((5 * S, 9 * S), s, font=ImageFont.truetype(G.DJ, 12 * S), fill=col)
            else:
                cd.rounded_rectangle([0, 0, 19 * S - 1, 27 * S - 1], radius=2 * S, fill=(70, 104, 166, 255), outline=OL, width=S)
                cd.rounded_rectangle([3 * S, 3 * S, 16 * S, 24 * S], radius=S, outline=(160, 186, 230, 255), width=S)
            c = c.rotate(-ang, resample=Image.BICUBIC, expand=True)
            im.alpha_composite(c, (int((16 + dx) * S - c.width / 2), int(17 * S - c.height / 2)))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


_prog_icon = OD.prog_icon


def _prog_icon_o21(kind, n):
    if kind in ('ships', 'durak'):
        return game_icon(kind, 'B', n)         # B: chosen 2026-12-17
    return _prog_icon(kind, n)


OD.prog_icon = _prog_icon_o21


def desk_for(prog, running):
    b = OD.desk(prog, MENUS)
    OD.dock(b, ['files', 'term', 'settings'], running)
    return b


# ------------------------------------------------------------------ the common pieces
def who_bar(b, x, y, w, me, opp, state, net=None, turn_me=True):
    """the bar over a game: me against the opponent, whose turn; net: the network line"""
    DK.gradv(b, x, y, w, 34, (248, 249, 251), (232, 236, 242))
    TK.rect(b, x, y + 33, w, 1, LINE)
    FR.text(b, B if turn_me else R, 13, x + 12, y + 22, me, ACC if turn_me else TXT)
    vx = x + 12 + FR.width(B, 13, me) + 10
    FR.text(b, R, 13, vx, y + 22, 'против', DIM)
    ox = vx + FR.width(R, 13, 'против') + 10
    FR.text(b, B if not turn_me else R, 13, ox, y + 22, opp, ACC if not turn_me else TXT)
    rx = x + w - 12
    if net:
        dot = GREEN if net[0] == 'ok' else (220, 150, 30)
        tw = FR.width(R, 12, net[1])
        FR.text(b, R, 12, rx - tw, y + 22, net[1], DIM)
        TK.rect(b, rx - tw - 14, y + 13, 8, 8, dot)
        rx -= tw + 24
    tw = FR.width(B, 13, state)
    TK.rect(b, rx - tw - 16, y + 6, tw + 16, 22, (220, 232, 250) if turn_me else (238, 240, 244))
    TK.frame(b, rx - tw - 16, y + 6, tw + 16, 22, ACC_L if turn_me else LINE, cut=True)
    FR.text(b, B, 13, rx - tw - 8, y + 22, state, ACC if turn_me else TXT)


def sea(b, x, y, c=22, ships=(), hits=(), miss=(), sunk=(), hover=None, ghost=None, bad=False):
    """a 10 x 10 field: letters over it, numbers on the left; ships: lists of cells"""
    for k in range(10):
        ctext(b, R, 12, x + k * c + c // 2, y - 5, LET[k], DIM)
        rtext(b, R, 12, x - 5, y + k * c + c // 2 + 5, str(k + 1), DIM)
    TK.rect(b, x, y, 10 * c + 1, 10 * c + 1, SEA_L)
    for r in range(10):
        for q in range(10):
            TK.rect(b, x + q * c + 1, y + r * c + 1, c - 1, c - 1, SEA)
    if hover:
        q, r = hover
        TK.rect(b, x + 1, y + r * c + 1, 10 * c - 1, c - 1, (206, 224, 244))
        TK.rect(b, x + q * c + 1, y + 1, c - 1, 10 * c - 1, (206, 224, 244))
        TK.rect(b, x + q * c + 1, y + r * c + 1, c - 1, c - 1, (176, 204, 240))
        TK.frame(b, x + q * c, y + r * c, c + 1, c + 1, ACC, cut=False)
    sunk_cells = set(p for s in sunk for p in s)
    for s in ships:
        qs, rs = [p[0] for p in s], [p[1] for p in s]
        x0, y0 = x + min(qs) * c + 2, y + min(rs) * c + 2
        w, h = (max(qs) - min(qs) + 1) * c - 3, (max(rs) - min(rs) + 1) * c - 3
        col = SHIP_D if s[0] in sunk_cells else SHIP
        DK.gradv(b, x0, y0, w, h, tuple(min(255, v + 30) for v in col), col)
        TK.frame(b, x0, y0, w, h, (40, 46, 60), cut=True)
    for s in sunk:
        if s in ships:
            continue
        qs, rs = [p[0] for p in s], [p[1] for p in s]
        x0, y0 = x + min(qs) * c + 2, y + min(rs) * c + 2
        w, h = (max(qs) - min(qs) + 1) * c - 3, (max(rs) - min(rs) + 1) * c - 3
        TK.rect(b, x0, y0, w, h, (236, 196, 192))
        TK.frame(b, x0, y0, w, h, HIT, cut=True)
    for (q, r) in miss:
        cx, cy = x + q * c + c // 2, y + r * c + c // 2
        TK.rect(b, cx - 2, cy - 2, 4, 4, (90, 110, 140))
    for (q, r) in hits:
        cx, cy = x + q * c + c // 2, y + r * c + c // 2
        for t in range(-6, 7):
            for dd in (0, 1):
                b[cy + t, cx + t + dd] = HIT
                b[cy + t, cx - t + dd] = HIT
    if ghost:
        cells, ok = ghost
        qs, rs = [p[0] for p in cells], [p[1] for p in cells]
        x0, y0 = x + min(qs) * c + 1, y + min(rs) * c + 1
        w, h = (max(qs) - min(qs) + 1) * c - 1, (max(rs) - min(rs) + 1) * c - 1
        b[y0:y0 + h, x0:x0 + w] = b[y0:y0 + h, x0:x0 + w] * 0.5 + np.array((150, 220, 160) if ok else (240, 150, 150)) * 0.5
        TK.frame(b, x0, y0, w, h, GREEN if ok else HIT, cut=False)


def around(s):
    out = set()
    for (q, r) in s:
        for dq in (-1, 0, 1):
            for dr in (-1, 0, 1):
                p = (q + dq, r + dr)
                if 0 <= p[0] < 10 and 0 <= p[1] < 10 and p not in s:
                    out.add(p)
    return out


def h(q, r, n):
    return [(q + k, r) for k in range(n)]


def v(q, r, n):
    return [(q, r + k) for k in range(n)]


FLEET = [h(1, 1, 4), v(7, 0, 3), h(0, 5, 3), v(9, 4, 2), h(3, 8, 2), h(6, 9, 2), [(4, 3)], [(2, 9)], [(5, 6)], [(9, 8)]]


def fleet_left(b, x, y, left, title='Осталось у соперника'):
    FR.text(b, R, 12, x, y, title, DIM)
    yy = y + 10
    for n in (4, 3, 2, 1):
        xx = x
        for k in range(5 - n):
            alive = k < left.get(n, 0)
            for j in range(n):
                TK.rect(b, xx + j * 11, yy, 10, 10, SHIP if alive else (214, 218, 226))
            xx += n * 11 + 8
        yy += 14


# ------------------------------------------------------------------ Морской бой
def ships_win(b, x, y, status, title='Морской бой'):
    w, hh = 600, 470
    cx, cy, cw, ch = OD.win(b, x, y, w, hh, title, True, ('min', 'close'))
    OD.status(b, cx, cy + ch - 24, cw, status)
    return cx, cy, cw, ch


def cell_a():
    b = desk_for('Морской бой', ['files', 'term', 'ships'])
    cx, cy, cw, ch = ships_win(b, 100, 40, 'Новая игра')
    sea(b, cx + 40, cy + 70)
    sea(b, cx + 320, cy + 70)
    ax, ay = 200, 110
    aw, ah = 400, 352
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
    TK.label(b, X + 24, Y + 140, 'Ваше имя в сети:', DIM)
    TK.field(b, X + 140, Y + 124, 210, 'Андрей', 'normal')
    FR.text(b, B, 13, X, Y + 182, 'Правила', TXT)
    OD.drop(b, X, Y + 192, 350, 'Классика: 10 × 10, корабли не касаются')
    TK.check(b, X, Y + 228, 'Попал — ходишь ещё раз', True)
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Играть', 'normal', False, default=True)
    OD.topbar(b, 'Морской бой', MENUS)
    return b


def cell_b():
    b = desk_for('Морской бой', ['files', 'term', 'ships'])
    cx, cy, cw, ch = ships_win(b, 100, 40, 'Расставьте корабли: тяните мышью, пробел — повернуть · против: компьютер (обычный)')
    who_bar(b, cx, cy, cw, 'Андрей', 'Компьютер', 'Расстановка')
    FR.text(b, B, 13, cx + 40, cy + 62, 'Ваше поле', TXT)
    placed = FLEET[:6] + FLEET[6:8]
    sea(b, cx + 40, cy + 90, ships=placed, ghost=(h(4, 5, 2), True))
    TK.rect(b, cx + 300, cy + 60, 1, 250, LINE)
    X = cx + 324
    FR.text(b, B, 13, X, cy + 62, 'Корабли', TXT)
    rows = ((4, 1, 0), (3, 2, 0), (2, 3, 1), (1, 4, 2))
    for k, (n, tot, left) in enumerate(rows):
        yy = cy + 82 + 30 * k
        for j in range(n):
            TK.rect(b, X + j * 19, yy, 18, 18, SHIP if left else (214, 218, 226))
            TK.frame(b, X + j * 19, yy, 18, 18, (40, 46, 60) if left else (190, 196, 206), cut=True)
        FR.text(b, R, 13, X + 90, yy + 14, '× %d' % left if left else 'все', TXT if left else DIM)
    TK.button(b, X, cy + 214, 120, 'Случайно', 'normal', False)
    TK.button(b, X + 130, cy + 214, 110, 'Очистить', 'normal', False)
    TK.button(b, X, cy + 250, 240, 'Готово', 'disabled', False, default=True)
    FR.text(b, R, 12, X, cy + 296, 'Корабли не касаются даже углами.', DIM)
    G.cursor_at(b, cx + 40 + 4 * 22 + 10, cy + 90 + 5 * 22 + 8)
    OD.topbar(b, 'Морской бой', MENUS)
    return b


def cell_c():
    b = desk_for('Морской бой', ['files', 'term', 'ships'])
    cx, cy, cw, ch = ships_win(b, 100, 32, 'Ход 23 · «Убит!» — четырёхпалубный · партия K7Q-42M', 'Морской бой — Петя')
    who_bar(b, cx, cy, cw, 'Андрей', 'Петя', 'Ваш ход', net=('ok', 'karabas.uk'))
    FR.text(b, B, 13, cx + 40, cy + 62, 'Ваше поле', TXT)
    FR.text(b, B, 13, cx + 320, cy + 62, 'Поле соперника', TXT)
    mine_hits = [(1, 1), (2, 1), (7, 0)]
    sea(b, cx + 40, cy + 90, ships=FLEET, hits=mine_hits, miss=[(0, 0), (4, 4), (8, 6), (2, 3), (6, 7), (9, 1)])
    s4 = v(2, 2, 4)
    s1 = [(7, 7)]
    sunk = [s4, s1]
    miss = sorted(around(s4) | around(s1) | {(5, 1), (8, 3), (0, 9), (6, 5)})
    sea(b, cx + 320, cy + 90, hits=s4 + s1 + [(5, 4)], miss=miss, sunk=sunk, hover=(6, 4))
    fleet_left(b, cx + 320, cy + 336, {4: 0, 3: 2, 2: 3, 1: 3})
    fleet_left(b, cx + 40, cy + 336, {4: 1, 3: 1, 2: 3, 1: 4}, 'Ваши корабли')
    G.cursor_at(b, cx + 320 + 6 * 22 + 8, cy + 90 + 4 * 22 + 8)
    OD.topbar(b, 'Морской бой', MENUS)
    return b


def code_box(b, x, y, code):
    cw_ = FR.width(B, 28, code)
    TK.rect(b, x, y, cw_ + 40, 52, (246, 248, 252))
    TK.frame(b, x, y, cw_ + 40, 52, ACC_L, cut=True)
    FR.text(b, B, 28, x + 20, y + 38, code, ACC)


def cell_d():
    b = desk_for('Дурак', ['files', 'term', 'durak'])
    ax, ay, aw, ah = 70, 36, 420, 280
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Пригласить по сети', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    X = ax + 20
    TK.label(b, X, ay + 56, 'Партия создана на karabas.uk. Код партии:')
    code_box(b, X, ay + 70, 'K7Q-42M')
    TK.button(b, X + 230, ay + 83, 140, 'Копировать', 'normal', False)
    TK.label(b, X, ay + 150, 'Передайте код сопернику: он выбирает')
    TK.label(b, X, ay + 168, '«Игра → Войти по коду» на своей Malvina.')
    FR.text(b, R, 12, X, ay + 192, 'Партия ждёт его 7 дней; ходы — хоть раз в день.', DIM)
    for k in range(8):                                     # a spinner
        a = k * np.pi / 4
        col = tuple(int(v_) for v_ in np.array(ACC) * (k + 1) / 8 + np.array(PAGE) * (7 - k) / 8)
        TK.rect(b, X + 8 + int(7 * np.cos(a)) - 1, ay + 226 + int(7 * np.sin(a)) - 1, 3, 3, col)
    TK.label(b, X + 26, ay + 231, 'Ждём соперника…')
    TK.button(b, ax + aw - 220, ay + ah - 40, 100, 'Отменить', 'normal', False)
    TK.button(b, ax + aw - 112, ay + ah - 40, 96, 'Ждать', 'normal', False, default=True)
    FR.text(b, R, 12, X, ay + ah + 16, '«Ждать» — окно закрывается, партия появится в «Мои партии».', (230, 236, 246))
    # «Войти по коду»
    ax, ay, aw, ah = 330, 356, 400, 190
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Войти по коду', False, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    TK.label(b, ax + 20, ay + 56, 'Код партии от друга:')
    TK.field(b, ax + 20, ay + 66, 200, 'M3X-9TA', 'normal')
    FR.text(b, R, 12, ax + 20, ay + 108, 'Дурак, подкидной, 36 карт · пригласил Петя', GREEN)
    FR.text(b, R, 12, ax + 20, ay + 126, '(проверено на karabas.uk при вводе)', DIM)
    TK.button(b, ax + aw - 214, ay + ah - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, ax + aw - 110, ay + ah - 40, 96, 'Войти', 'normal', False, default=True)
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_e():
    b = desk_for('Морской бой', ['files', 'term', 'ships'])
    x, y, w, hh = 60, 50, 680, 420
    cx, cy, cw, ch = OD.win(b, x, y, w, hh, 'Мои партии', True, ('close',))
    TK.label(b, cx + 16, cy + 26, 'Сетевые партии всех игр · karabas.uk ·')
    FR.text(b, R, 13, cx + 16 + FR.width(R, 13, 'Сетевые партии всех игр · karabas.uk · ') , cy + 26, 'обновлено 18:01', DIM)
    TK.button(b, cx + cw - 116, cy + 8, 100, 'Обновить', 'normal', False)
    cols = (('Игра', 16), ('Соперник', 190), ('Состояние', 310), ('Последний ход', 470), ('Код', 590))
    ty = cy + 44
    TK.rect(b, cx + 10, ty, cw - 20, 24, (236, 238, 242))
    for (t, ox) in cols:
        FR.text(b, B, 12, cx + ox, ty + 16, t, TXT)
    rows = (('ships', 'Морской бой', 'Петя', 'Ваш ход', 'сегодня 17:52', 'K7Q-42M', 'me'),
            ('durak', 'Дурак', 'Маша', 'Ваш ход', 'вчера 23:10', 'P2D-7KE', 'me'),
            ('ships', 'Морской бой', '—', 'Ждём соперника', 'сегодня 18:00', 'Z4R-1QH', 'wait'),
            ('durak', 'Дурак', 'Петя', 'Ход соперника', '15 дек 21:40', 'M3X-9TA', 'them'),
            ('ships', 'Морской бой', 'Олег', 'Вы выиграли', '14 дек 19:05', 'A8B-3CC', 'end'),
            ('durak', 'Дурак', 'Маша', 'Вы — дурак', '12 дек 22:30', 'H6J-2LW', 'end'))
    for k, (kind, game, opp, st, last, code, how) in enumerate(rows):
        yy = ty + 26 + 28 * k
        sel = k == 0
        if sel:
            TK.rect(b, cx + 10, yy, cw - 20, 28, ACC)
        tc = WHITE if sel else TXT
        DS.put(b, game_icon(kind, 'A', 16), cx + 16, yy + 6)
        FR.text(b, R, 13, cx + 38, yy + 19, game, tc)
        FR.text(b, R, 13, cx + 190, yy + 19, opp, tc)
        scol = {'me': ACC, 'them': TXT, 'wait': (200, 130, 20), 'end': DIM}[how]
        FR.text(b, B if how == 'me' else R, 13, cx + 310, yy + 19, st, tc if sel else scol)
        FR.text(b, R, 13, cx + 470, yy + 19, last, tc if sel else DIM)
        FR.text(b, R, 13, cx + 590, yy + 19, code, tc if sel else DIM)
    TK.frame(b, cx + 10, ty, cw - 20, 26 + 28 * 6 + 6, LINE, cut=False)
    by = cy + ch - 46
    TK.button(b, cx + 16, by, 150, 'Войти по коду…', 'normal', False)
    TK.button(b, cx + 176, by, 140, 'Убрать из списка', 'normal', False)
    TK.button(b, cx + cw - 116, by, 100, 'Открыть', 'normal', False, default=True)
    FR.text(b, R, 12, cx + 16, by - 12, 'Ход ждёт вас в 2 партиях · Партия без ходов 30 дней удаляется с сервера.', DIM)
    OD.topbar(b, 'Морской бой', MENUS)
    return b


def cell_f():
    b = desk_for('Морской бой', ['files', 'term', 'ships'])
    cx, cy, cw, ch = ships_win(b, 100, 40, 'Ход 9 · за этим компьютером')
    who_bar(b, cx, cy, cw, 'Андрей', 'Маша', 'Ход: Маша', turn_me=False)
    TK.rect(b, cx, cy + 35, cw, ch - 35 - 24, (54, 70, 100))
    for yy in range(cy + 35, cy + ch - 24, 6):
        TK.rect(b, cx, yy, cw, 1, (60, 78, 110))
    ctext(b, B, 22, cx + cw // 2, cy + 150, 'Ход Маши', WHITE)
    ctext(b, R, 13, cx + cw // 2, cy + 180, 'Андрей, отвернитесь: сейчас откроется поле Маши.', (210, 220, 236))
    TK.button(b, cx + cw // 2 - 90, cy + 214, 180, 'Показать поле', 'normal', True, default=True)
    ctext(b, R, 12, cx + cw // 2, cy + 264, 'или пробел', (170, 184, 208))
    OD.topbar(b, 'Морской бой', MENUS)
    return b


# ------------------------------------------------------------------ Дурак
CW_, CH_ = G.CW_, G.CH_


def durak_win(b, status, title='Дурак'):
    x, y, w, hh = 60, 28, 680, 534
    cx, cy, cw, ch = OD.win(b, x, y, w, hh, title, True, ('min', 'max', 'close'))
    TK.rect(b, cx, cy, cw, ch - 24, G.FELT)
    OD.status(b, cx, cy + ch - 24, cw, status)
    return cx, cy, cw, ch


def felt_text(b, x, y, s, bold=False, col=(214, 236, 222)):
    FR.text(b, B if bold else R, 13, x, y, s, col)


def cell_g():
    b = desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = durak_win(b, 'Подкидной, 36 карт · против: компьютер (обычный) · Козырь ♦ · в колоде 11')
    # the opponent's hand
    for k in range(5):
        G.card(b, cx + 230 + 30 * k, cy + 12, 0, '♠', up=False)
    felt_text(b, cx + 230, cy + 140, 'Компьютер · 5 карт · ходит')
    # the deck: the trump under it, across
    tx, ty = cx + 22, cy + 200
    trump = np.zeros((CH_, CW_, 3), np.int32)
    G.card(trump, 0, 0, 7, '♦')     # 8♦
    rot = np.rot90(trump, 1)
    mask = rot.sum(axis=2) > 0
    reg = b[ty + 20:ty + 20 + CW_, tx:tx + CH_]
    reg[mask] = rot[mask]
    G.card(b, tx + 30, ty, 0, '♠', up=False)
    felt_text(b, tx, ty + 130, 'в колоде 11', False)
    # the table: attack / beaten pairs
    pairs = (((6, '♣'), (10, '♣')), ((8, '♥'), (6, '♦')), ((10, '♠'), None))
    for k, (att, de) in enumerate(pairs):
        px = cx + 200 + k * 120
        G.card(b, px, cy + 180, att[0], att[1])
        if de:
            G.card(b, px + 18, cy + 200, de[0], de[1])
    slot_x = cx + 200 + 2 * 120 + 18
    TK.frame(b, slot_x - 3, cy + 197, CW_ + 6, CH_ + 6, (250, 210, 90), cut=False)
    TK.frame(b, slot_x - 2, cy + 198, CW_ + 4, CH_ + 4, (250, 210, 90), cut=False)
    felt_text(b, cx + 200, cy + 335, 'Бьётесь: валет ♠ — побить старшей пикой или козырем ♦', True, (250, 230, 170))
    # my hand: playable lifted
    hand = ((5, '♣', 0), (7, '♥', 0), (11, '♠', 1), (12, '♠', 1), (5, '♦', 1), (9, '♦', 1), (0, '♦', 1))
    hx = cx + cw // 2 - (len(hand) - 1) * 44 // 2 - CW_ // 2
    for k, (r_, s_, ok) in enumerate(hand):
        G.card(b, hx + 44 * k, cy + 356 - (14 if ok else 0), r_, s_, sel=(k == 4))
    felt_text(b, cx + 14, cy + ch - 24 - 14, 'Андрей · 7 карт')
    TK.button(b, cx + cw - 120, cy + ch - 24 - 46, 104, 'Беру', 'normal', True)
    G.cursor_at(b, hx + 44 * 4 + 20, cy + 356 - 14 + 30)
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_h():
    b = desk_for('Дурак', ['files', 'term', 'durak'])
    cx, cy, cw, ch = durak_win(b, 'Подкидной, 36 карт · партия P2D-7KE · Маша', 'Дурак — Маша')
    who_bar(b, cx, cy, cw, 'Андрей', 'Маша', 'Партия окончена', net=('ok', 'karabas.uk'), turn_me=False)
    felt_text(b, cx + 14, cy + 60, 'Маша вышла: карт у неё нет, колода пуста.')
    for k in range(3):
        G.card(b, cx + 270 + 40 * k, cy + 350, [8, 11, 12][k], ['♣', '♥', '♠'][k])
    felt_text(b, cx + 270, cy + 340, 'У вас остались:')
    bx, by, bw, bh = cx + cw // 2 - 160, cy + 220, 320, 130
    FR.shadow(b, (bx, by, bw, bh))
    TK.rect(b, bx, by, bw, bh, WHITE)
    TK.frame(b, bx, by, bw, bh, LINE, cut=False)
    ctext(b, B, 18, bx + bw // 2, by + 36, 'Вы — дурак!', TXT)
    ctext(b, R, 13, bx + bw // 2, by + 60, 'Счёт с Машей: 3 : 4 · 14 ходов', DIM)
    TK.button(b, bx + 20, by + bh - 42, 130, 'Реванш', 'normal', False, default=True)
    TK.button(b, bx + bw - 150, by + bh - 42, 130, 'Мои партии', 'normal', False)
    OD.menu(b, 50, 24, [('Новая…', 'F2', 'normal'), ('Пригласить по сети…', '', 'normal'), ('Войти по коду…', '', 'normal'),
                        ('Мои партии…', 'F5', 'hover'), None, ('Подкидной', '', 'checked'), ('Переводной', '', 'normal'),
                        ('36 карт', '', 'checked'), ('52 карты', '', 'normal'), None, ('Сдаться', '', 'normal'),
                        ('Рекорды…', '', 'normal'), ('Звук', '', 'checked'), None, ('Закрыть', 'Ctrl+W', 'normal')], w=250)
    OD.topbar(b, 'Дурак', MENUS, open_menu='Игра')
    return b


def cell_i():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 90, 70, 620, 260, 'Значки игр', True, ('close',))
    names = {'ships': 'Морской бой', 'durak': 'Дурак'}
    for k, kind in enumerate(('ships', 'durak')):
        y = cy + 20 + k * 104
        FR.text(b, B, 13, cx + 20, y + 30, names[kind], TXT)
        for j, var in enumerate('AB'):
            x = cx + 150 + j * 220
            DS.put(b, game_icon(kind, var, 48), x, y)
            DS.put(b, game_icon(kind, var, 24), x + 60, y + 12)
            DS.put(b, game_icon(kind, var, 16), x + 92, y + 16)
            FR.text(b, R, 12, x + 120, y + 30, var, TXT)
    return b


def main():
    OD.sheet('О21.0: игры с соперником — общее, «Морской бой», «Дурак» (800×600, 1:1)',
             [('A: «Новая игра» — общее окно всех игр: кто соперник, правила', cell_a()),
              ('B: Морской бой: расстановка, корабль тянут мышью (зелёный — можно)', cell_b()),
              ('C: Морской бой по сети: ваш ход, четырёхпалубный убит, вокруг — промахи сами', cell_c()),
              ('D: «Пригласить по сети» (код) и «Войти по коду»', cell_d()),
              ('E: «Мои партии» — сетевые партии всех игр (переписка)', cell_e()),
              ('F: Морской бой за этим компьютером: занавес между ходами', cell_f()),
              ('G: Дурак против компьютера: вы бьётесь, карты, которыми можно, приподняты', cell_g()),
              ('H: Дурак по сети: проиграли, меню «Игра» (общие пункты сверху)', cell_h()),
              ('I: значки, по два варианта (A стоит в Dock на кадрах)', cell_i())],
             [
              'Две программы: /disk/Programs/Games/Ships.mvx «Морской бой», Durak.mvx «Дурак»;',
              '    меню «Игра» / «Справка» как у Б1.8, F2 — «Новая…» (окно A).',
              'Соперник у всех игр одинаково: компьютер (Лёгкий / Обычный / Сильный), человек за этим компьютером,',
              '    по сети (пригласить кодом / войти по коду). У Дурака «за этим компьютером» нет (карты на виду);',
              '    в Морском бое — занавес F между ходами.',
              'Сеть: короткие HTTP-запросы к karabas.uk (порт 80), опрос раз в 2–3 с в открытой партии; полоса сверху —',
              '    чей ход и связь (зелёная / жёлтая точка). Код партии — 6 знаков (K7Q-42M) без похожих (0 / O, 1 / I).',
              '    Переписка: закрыли окно — партия ждёт на сервере; «Мои партии» (E) — общие для всех игр.',
              'Морской бой: 10×10, 1×4, 2×3, 3×2, 4×1, не касаются; попал — ходишь ещё (флажок); вокруг убитого',
              '    промахи ставятся сами; расстановка мышью, «Случайно». По сети расстановку знает только своя',
              '    машина: на сервер — её хеш в начале, сама расстановка — в конце (обе машины сверяют её с хешем и ответами).',
              'Дурак: подкидной и переводной, 36 или 52 карты, двое; «Атласная» колода Косынки. По сети колоду',
              '    тасует и сдаёт сервер, каждому — только его карты. Карту на стол — тянуть или щелчок;',
              '    «Беру» / «Бито» — кнопка справа; карты, которыми можно ходить, приподняты.',
              'Имя в сети и токен игрока — в games.cfg (без паролей: HTTP без TLS). Рекорды — счёт с каждым',
              '    соперником и против компьютера по уровням.'],
             'o21-games.png')


def c_table(name, im, comment):
    return G.c_table(name, im, comment)



def emit(kind):
    """the program's pictures, committed: icon.png (MVX2) and the About box's 48 x 48 (ARGB4444)"""
    gen = '/* generated by docs/sketches/o21_games.py --emit %s (the approved sketch o21-games.png): do not edit. ARGB4444. */' % kind
    app = os.path.join(HERE, '..', '..', 'sdk', 'apps', kind)
    os.makedirs(app, exist_ok=True)
    im = game_icon(kind, 'B', 48)
    im.save(os.path.join(app, 'icon.png'))
    out = [gen] + c_table('icon48', im, 'the icon (B, chosen 2026-12-17)')
    open(os.path.join(app, kind[:4] + 'pics.h'), 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--emit']:
        emit(sys.argv[2])
        sys.exit(0)
    main()
