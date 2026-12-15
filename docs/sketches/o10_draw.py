#!/usr/bin/env python3
"""О10.4 sketch for approval: drawing, the mouse and the keys in CANVAS (docs/sketches/o10-basic: spiral.bas,
money.bas, draw.bas). Drawn as the machine will draw it - 1 pixel, no smoothing (gfx: mv_plot / mv_line / mv_fill),
the colours cut to RGB565; circles by the midpoint rule, filled ones by spans; TEXT in the system font (13 or a size).
    python3 docs/sketches/o10_draw.py  ->  docs/sketches/o10-draw.png
"""
import colorsys
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o7_media as M     # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, LINE, PAGE = TK.TXT, TK.LINE, TK.PAGE
WHITE = (255, 255, 255)


def c565(c):
    r, g, b = c
    r, g, b = r >> 3, g >> 2, b >> 3
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def hsv(h, s, v):
    r, g, b = colorsys.hsv_to_rgb((h % 360) / 360, s / 100, v / 100)
    return (int(r * 255), int(g * 255), int(b * 255))


class Canvas:
    """a CANVAS at (x, y) of the screen buffer, w x h: what BASIC's words will do, clipped to it"""
    def __init__(s, b, x, y, w, h):
        s.b, s.x, s.y, s.w, s.h = b, x, y, w, h

    def pset(s, x, y, c):
        x, y = int(round(x)), int(round(y))
        if 0 <= x < s.w and 0 <= y < s.h:
            s.b[s.y + y, s.x + x] = c565(c)

    def cls(s, c=WHITE):
        s.b[s.y:s.y + s.h, s.x:s.x + s.w] = c565(c)

    def box(s, x, y, w, h, c, fill=False):
        x, y, w, h = int(x), int(y), int(w), int(h)
        if fill:
            for yy in range(y, y + h):
                for xx in range(x, x + w):
                    s.pset(xx, yy, c)
        else:
            for xx in range(x, x + w):
                s.pset(xx, y, c); s.pset(xx, y + h - 1, c)
            for yy in range(y, y + h):
                s.pset(x, yy, c); s.pset(x + w - 1, yy, c)

    def line(s, x0, y0, x1, y1, c):
        x0, y0, x1, y1 = int(round(x0)), int(round(y0)), int(round(x1)), int(round(y1))
        dx, dy = abs(x1 - x0), -abs(y1 - y0)
        sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
        e = dx + dy
        while True:
            s.pset(x0, y0, c)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * e
            if e2 >= dy:
                e += dy; x0 += sx
            if e2 <= dx:
                e += dx; y0 += sy

    def circle(s, cx, cy, r, c, fill=False):
        cx, cy, r = int(round(cx)), int(round(cy)), int(r)
        if fill:
            for dy in range(-r, r + 1):
                dx = int(math.isqrt(r * r + r - dy * dy)) if r * r + r - dy * dy >= 0 else -1
                for xx in range(cx - dx, cx + dx + 1):
                    s.pset(xx, cy + dy, c)
            return
        x, y, d = r, 0, 1 - r
        while x >= y:
            for px, py in ((x, y), (y, x), (-y, x), (-x, y), (-x, -y), (-y, -x), (y, -x), (x, -y)):
                s.pset(cx + px, cy + py, c)
            y += 1
            if d < 0:
                d += 2 * y + 1
            else:
                x -= 1
                d += 2 * (y - x) + 1

    def text(s, x, y, t, c=TXT, px=13):
        """TEXT c, x, y, s$ [, colour [, size]]: x, y the top-left; the system font"""
        FR.text(s.b, R, px, s.x + x, s.y + y + round(px * 0.93), t, c565(c))


def screen(prog, menus=()):
    b = OD.desk(prog, menus)
    OD.topbar(b, prog, menus)
    OD.dock(b, ['files', 'term', 'settings'], [])
    return b


# ------------------------------------------------------------------ spiral.bas
def cell_a():
    b = screen('Узоры')
    cx, cy, cw, ch = OD.win(b, 130, 70, 522, 386, 'Узоры')
    p = Canvas(b, cx + 12, cy + 12, 336, 336)
    p.cls(WHITE)
    for i in range(0, 337, 24):
        p.line(i, 0, i, 335, (232, 236, 242))
        p.line(0, i, 335, i, (232, 236, 242))
    for a in range(0, 231, 3):
        t = a * math.pi / 180
        r = 140 * abs(math.sin(6 * t / 2))
        p.circle(168 + r * math.cos(t), 168 + r * math.sin(t), 6, hsv(a, 70, 90))
    TK.label(b, cx + 362, cy + 29, 'Лепестков')
    M.slider(b, cx + 362, cy + 38, 146, 0.4)
    TK.label(b, cx + 362, cy + 85, 'Шаг, градусы')
    OD.spin(b, cx + 362, cy + 92, 80, '03')
    TK.label(b, cx + 362, cy + 141, 'Цвет')
    OD.drop(b, cx + 362, cy + 148, 146, 'Радуга')
    TK.check(b, cx + 362, cy + 186, 'сетка', True)
    OD.progress(b, cx + 362, cy + 290, 146, 230 / 360)
    TK.button(b, cx + 362, cy + 316, 70, 'Стоп', 'normal', True, default=True)
    TK.button(b, cx + 438, cy + 316, 70, 'Чисто', 'normal', True)
    return b


# ------------------------------------------------------------------ money.bas, «Итоги»
def cell_b():
    b = screen('Расходы', ('Файл', 'Справка'))
    cx, cy, cw, ch = OD.win(b, 110, 60, 562, 406, 'Расходы')
    TK.rect(b, cx, cy, cw, ch, PAGE)
    TK.tabs(b, cx + 12, cy + 10, ['Список', 'Итоги'], 1, True, w=536)
    TK.frame(b, cx + 12, cy + 36, 536, 334, LINE, cut=False)
    p = Canvas(b, cx + 24, cy + 48, 512, 300)
    p.cls((247, 247, 247))
    by = [('Еда', 664), ('Дорога', 2520), ('Дом', 360)]
    all_ = sum(v for _, v in by)
    for i, (k, v) in enumerate(by):
        h = int(240 * v / all_)
        p.box(40 + i * 110, 270 - h, 70, h, hsv(i * 80, 55, 85), True)
        p.text(40 + i * 110, 278, '%s: %d' % (k, v))
    return b


# ------------------------------------------------------------------ draw.bas
INKS = [(30, 30, 30), (210, 60, 50), (40, 150, 90), (60, 90, 200), (240, 180, 40)]


def stroke(p, pts, ink, size):
    def dot(x, y):
        p.circle(x, y, size // 2, INKS[ink], True)
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        if size == 1:
            p.line(x1, y1, x2, y2, INKS[ink])
            continue
        n = max(int(abs(x2 - x1)), int(abs(y2 - y1)), 1)
        for k in range(1, n + 1):
            dot(x1 + (x2 - x1) * k / n, y1 + (y2 - y1) * k / n)


def cell_c():
    b = screen('Рисунок', ('Файл',))
    cx, cy, cw, ch = OD.win(b, 99, 60, 602, 446, 'Рисунок')
    p = Canvas(b, cx + 12, cy + 12, 576, 360)
    p.cls(WHITE)
    stroke(p, [(20, 300), (120, 296), (240, 304), (360, 298), (556, 302)], 2, 6)        # grass
    for a in range(0, 360, 30):                                                         # the sun
        t = a * math.pi / 180
        stroke(p, [(470 + 46 * math.cos(t), 70 + 46 * math.sin(t)),
                   (470 + 64 * math.cos(t), 70 + 64 * math.sin(t))], 4, 2)
    p.circle(470, 70, 34, INKS[4], True)
    stroke(p, [(110, 296), (110, 190), (230, 190), (230, 296)], 0, 2)                    # the house
    stroke(p, [(98, 196), (170, 130), (242, 196)], 1, 4)
    p.box(140, 220, 36, 30, INKS[3])
    p.line(158, 220, 158, 249, INKS[3])
    p.line(140, 235, 175, 235, INKS[3])
    stroke(p, [(300, 120), (320, 110), (340, 120)], 0, 1)                                # birds
    stroke(p, [(340, 120), (360, 110), (380, 120)], 0, 1)
    stroke(p, [(260, 180), (290, 160), (330, 175), (372, 150), (400, 168)], 1, 3)       # being drawn
    q = Canvas(b, cx + 12, cy + 384, 150, 24)
    q.cls((244, 245, 247))
    for i in range(5):
        q.box(i * 30 + 3, 3, 24, 18, INKS[i], True)
    q.box(1 * 30 + 1, 1, 28, 22, (60, 66, 74))
    TK.label(b, cx + 176, cy + 401, 'Цвет: красный, толщина 3.  1–5 — цвет, + − толщина, C — чисто')
    return b


def main():
    OD.sheet('О10.4: рисование, мышь и клавиши в CANVAS — spiral.bas, money.bas, draw.bas (800×600, 1:1)',
             [('A: spiral.bas — CIRCLE и LINE по таймеру (1 пиксель, без сглаживания, цвета RGB565, HSV)', cell_a()),
              ('B: money.bas, вкладка «Итоги» — BOX … FILL и TEXT', cell_b()),
              ('C: draw.bas — рисуют мышью (PRESSED / DRAGGED), цвет — щелчок по образцу или 1–5 (KEY)', cell_c())],
             ['Рисует сама программа и только в своих CANVAS: CLS c [, цвет], PSET c, x, y [, цвет], LINE c, x1, y1, x2, y2 [, цвет],',
              '  BOX c, x, y, ш, в [, цвет] [, FILL], CIRCLE c, x, y, r [, цвет] [, FILL], TEXT c, x, y, s$ [, цвет [, размер 10…24]] (x, y — левый верх),',
              '  IMAGE c, x, y, путь$ (BMP / PNG / JPEG), SAVEIMAGE c, путь$ (PNG); цвет — RGB(r, g, b), HSV(h, s, v); без цвета — чёрный.',
              'Как машина: линия 1 пиксель, без сглаживания; что за краем CANVAS — отрезано. На экран — при ожидании (WAIT EVENT, SLEEP, INPUT, диалог).',
              'Рисунок хранится у программы: окно перекрыли, свернули, растянули — он на месте; новое место растянутого CANVAS — цветом последнего CLS.',
              'Мышь в CANVAS: PRESSED (нажата), DRAGGED (ведут с нажатой), RELEASED; e.x, e.y — внутри CANVAS; e.value — кнопка (1 левая, 2 правая).',
              'Клавиши: KEY, пока CANVAS в фокусе (щелчок по нему или FOCUS c): e.key$ — буква или имя ("LEFT", "ENTER", "ESC", "F1" …), e.value — Shift 1 + Ctrl 2 + Alt 4.',
              'Звук (без картинки): BEEP частота, мс — ждёт, пока звучит; PLAY путь$ — WAV / MOD / MIDI играет, пока программа работает дальше; PLAY STOP.'],
             'o10-draw.png')


if __name__ == '__main__':
    main()
