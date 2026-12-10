#!/usr/bin/env python3
"""Б1.3 sketch for approval: «Часы», in the approved look (o6_desk.py's desktop, toolkit B):
    b13-clock.png  A: Часы, стрелочные; B: Часы, цифровые + меню «Вид»; C: Секундомер с кругами;
                   D: Таймер, установка; E: Таймер идёт + «Время вышло»; F: значок, варианты
    python3 docs/sketches/b13_clock.py  ->  docs/sketches/b13-clock.png
Fonts: those of the OS (sdk/fonts: Liberation Sans 10..24, Mono 13 / 16); the big digits (56 px) are NEW: a generated
table of 0-9 : . only (like sdk/src/sw/fonts), the program draws them by mv_mask."""
import math
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
DIM = (100, 106, 116)
GREEN = (40, 140, 70)
RED = (200, 50, 40)
MENUS = ('Файл', 'Вид', 'Справка')
TABS = ['Часы', 'Секундомер', 'Таймер']
WW, WH = 340, 440               # the window: the same size on every page, not resizable

_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    """FR.window writes sample lines into a window's page: not here"""
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample


def centre(b, font, px, cx, y, s, col):
    FR.text(b, font, px, cx - FR.width(font, px, s) // 2, y, s, col)


# ------------------------------------------------------------------ the window with its pages
def clock_win(b, x, y, page, focus=True):
    cx, cy, cw, ch = OD.win(b, x, y, WW, WH, 'Часы', focus, ('min', 'close'))
    TK.tabs(b, cx + 10, cy + 10, TABS, page, False, w=cw - 20)
    return cx, cy + 46, cw, ch - 46


# ------------------------------------------------------------------ the face (drawn by the program: ARGB4444, mv_blend)
def face(n, h, m, s, dark=False):
    S = 4
    N = n * S
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = N / 2
    rim = (60, 66, 78, 255)
    d.ellipse((S, S, N - S, N - S), fill=(40, 44, 54, 255) if dark else (252, 252, 253, 255), outline=rim, width=3 * S)
    ink = (236, 238, 242, 255) if dark else (40, 44, 54, 255)
    for k in range(60):
        a = math.radians(k * 6)
        r0 = c - 6 * S
        r1 = r0 - (12 * S if k % 5 == 0 else 5 * S)
        w = int(2.6 * S) if k % 5 == 0 else int(1.0 * S)
        d.line((c + r0 * math.sin(a), c - r0 * math.cos(a), c + r1 * math.sin(a), c - r1 * math.cos(a)), fill=ink, width=w)
    from PIL import ImageFont
    f = ImageFont.truetype(R, 17 * S)
    for k in range(1, 13):
        a = math.radians(k * 30)
        r = c - 32 * S
        t = str(k)
        bb = d.textbbox((0, 0), t, font=f)
        d.text((c + r * math.sin(a) - (bb[2] + bb[0]) / 2, c - r * math.cos(a) - (bb[3] + bb[1]) / 2), t, font=f, fill=ink)

    def hand(angle, length, width, col, tail=0):
        a = math.radians(angle)
        dx, dy = math.sin(a), -math.cos(a)          # along the hand (screen y down)
        nx, ny = -dy, dx                            # across it
        x0, y0 = c - tail * dx, c - tail * dy
        x1, y1 = c + length * dx, c + length * dy
        w0, w1 = width / 2, width / 4
        d.polygon([(x0 + nx * w0, y0 + ny * w0), (x1 + nx * w1, y1 + ny * w1), (x1 - nx * w1, y1 - ny * w1),
                   (x0 - nx * w0, y0 - ny * w0)], fill=col)
    hand((h % 12 + m / 60) * 30, c * 0.52, 7 * S, ink, 10 * S)
    hand((m + s / 60) * 6, c * 0.78, 5 * S, ink, 12 * S)
    hand(s * 6, c * 0.84, 1.6 * S, (210, 50, 40, 255), 18 * S)
    d.ellipse((c - 5 * S, c - 5 * S, c + 5 * S, c + 5 * S), fill=(210, 50, 40, 255))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def big(b, cx, y, s, px=56, col=TXT):
    """the big digits (the new table, Liberation Sans 56, tabular: every digit as wide as 0)"""
    dw = FR.width(R, px, '0')
    w = sum(dw if ch.isdigit() else FR.width(R, px, ch) for ch in s)
    x = cx - w // 2
    for ch in s:
        cw = dw if ch.isdigit() else FR.width(R, px, ch)
        FR.text(b, R, px, x + (cw - FR.width(R, px, ch)) // 2, y, ch, col)
        x += cw


# ------------------------------------------------------------------ cells
def cell_a():
    b = OD.desk('Часы', MENUS)
    OD.topbar(b, 'Часы', MENUS)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['clock'])
    x, y, w, h = clock_win(b, 230, 50, 0)
    DS.put(b, face(260, 10, 9, 42), x + (w - 260) // 2, y + 14)
    centre(b, R, 16, x + w // 2, y + 306, 'четверг, 10 декабря 2026', TXT)
    centre(b, R, 13, x + w // 2, y + 330, 'UTC+3 · время платы', DIM)
    return b


def cell_b():
    b = OD.desk('Часы', MENUS)
    mx = OD.topbar(b, 'Часы', MENUS, open_menu='Вид')
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['clock'])
    x, y, w, h = clock_win(b, 230, 50, 0)
    big(b, x + w // 2 - 20, y + 170, '10:09')
    FR.text(b, R, 24, x + w // 2 + 82, y + 170, '42', DIM)
    centre(b, R, 16, x + w // 2, y + 214, 'четверг, 10 декабря 2026', TXT)
    centre(b, R, 13, x + w // 2, y + 330, 'UTC+3 · время платы', DIM)
    OD.menu(b, mx, 23, [('Стрелочные', 'Ctrl+1', 'normal'), ('Цифровые', 'Ctrl+2', 'checked'), None,
                        ('С секундами', 'Ctrl+S', 'checked'), ('24 часа', '', 'checked'), None,
                        ('Часы', 'F1', 'normal'), ('Секундомер', 'F2', 'hover'), ('Таймер', 'F3', 'normal')], w=220)
    return b


def cell_c():
    b = OD.desk('Часы', MENUS)
    OD.topbar(b, 'Часы', MENUS)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['clock'])
    x, y, w, h = clock_win(b, 230, 50, 1)
    big(b, x + w // 2, y + 70, '01:23,4')
    centre(b, R, 13, x + w // 2, y + 92, 'круг 4 · 00:18,2', DIM)
    bw = 120
    TK.button(b, x + w // 2 - bw - 6, y + 108, bw, 'Круг', 'normal', False)
    TK.button(b, x + w // 2 + 6, y + 108, bw, 'Стоп', 'normal', False, default=True)
    ty = y + 150
    TK.rect(b, x + 10, ty, w - 20, 22, (240, 242, 245))
    TK.frame(b, x + 10, ty, w - 20, h - 160, LINE)
    for t, xx in (('№', 22), ('Круг', 90), ('Всего', 220)):
        FR.text(b, B, 12, x + xx, ty + 15, t, TXT)
    rows = [('4', '00:18,2', '01:23,4', None), ('3', '00:19,8', '01:05,2', RED), ('2', '00:21,0', '00:45,4', None),
            ('1', '00:24,4', '00:24,4', None)]
    rows = [('4', '00:18,2', '01:23,4', GREEN), ('3', '00:19,8', '01:05,2', None), ('2', '00:21,0', '00:45,4', None),
            ('1', '00:24,4', '00:24,4', RED)]
    for k, (n, lap, tot, col) in enumerate(rows):
        yy = ty + 24 + k * 22
        FR.text(b, R, 13, x + 22, yy + 15, n, TXT)
        FR.text(b, R, 13, x + 90, yy + 15, lap, col or TXT)
        FR.text(b, R, 13, x + 220, yy + 15, tot, DIM)
    FR.text(b, R, 11, x + 16, y + h - 18, 'зелёный — лучший круг, красный — худший', DIM)
    return b


def cell_d():
    b = OD.desk('Часы', MENUS)
    OD.topbar(b, 'Часы', MENUS)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['clock'])
    x, y, w, h = clock_win(b, 230, 50, 2)
    # three number fields (MV_UI_NUMBER): hours, minutes, seconds
    fx = x + 24
    for k, (v, u) in enumerate((('0', 'ч'), ('5', 'мин'), ('00', 'с'))):
        xx = fx + k * 100
        TK.field(b, xx, y + 30, 56, v, 'focus' if k == 1 else 'normal')
        TK.rect(b, xx + 56, y + 30, 14, 26, (236, 238, 242))
        TK.frame(b, xx + 56, y + 30, 14, 26, (190, 196, 206))
        FR.text(b, R, 9, xx + 59, y + 41, '▲', DIM)
        FR.text(b, R, 9, xx + 59, y + 53, '▼', DIM)
        FR.text(b, R, 13, xx + 74, y + 48, u, TXT)
    TK.label(b, x + 34, y + 92, 'Быстро:')
    for k, t in enumerate(('1 мин', '3 мин', '5 мин', '10 мин', '25 мин')):
        TK.button(b, x + 34 + (k % 3) * 92, y + 102 + (k // 3) * 34, 84, t, 'hover' if k == 2 else 'normal', False)
    TK.label(b, x + 34, y + 196, 'Звук:')
    TK.field(b, x + 90, y + 180, 130, 'Звонок', 'normal')
    FR.text(b, R, 11, x + 206, y + 197, '▼', DIM)
    TK.button(b, x + 228, y + 180, 76, 'Слушать', 'normal', False)
    TK.check(b, x + 34, y + 222, 'Повторять до «Стоп»', True)
    TK.button(b, x + w // 2 - 70, y + h - 50, 140, 'Старт', 'normal', False, default=True)
    return b


def ring(n, frac):
    S = 4
    N = n * S
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((4 * S, 4 * S, N - 4 * S, N - 4 * S), outline=(220, 224, 232, 255), width=8 * S)
    d.arc((4 * S, 4 * S, N - 4 * S, N - 4 * S), -90, -90 + 360 * frac, fill=ACC + (255,), width=8 * S)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_e():
    b = OD.desk('Часы', MENUS)
    OD.topbar(b, 'Часы', MENUS)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['clock'])
    x, y, w, h = clock_win(b, 60, 50, 2)
    DS.put(b, ring(240, 0.84), x + (w - 240) // 2, y + 14)
    big(b, x + w // 2, y + 152, '04:12')
    centre(b, R, 13, x + w // 2, y + 178, 'из 5:00 · в 10:14', DIM)
    bw = 120
    TK.button(b, x + w // 2 - bw - 6, y + 280, bw, 'Сброс', 'normal', False)
    TK.button(b, x + w // 2 + 6, y + 280, bw, 'Пауза', 'normal', False, default=True)
    FR.text(b, R, 11, x + 16, y + h - 18, 'окно можно свернуть: таймер идёт', DIM)
    # the end: the alert (ui), the sound repeats until «Стоп»; the Dock icon jumps
    x2, y2 = 430, 180
    cx, cy, cw, ch = OD.win(b, x2, y2, 300, 150, 'Часы', True, ('close',))
    DS.put(b, clock_icon('B', 40), cx + 18, cy + 18)
    FR.text(b, B, 16, cx + 72, cy + 36, 'Время вышло', TXT)
    FR.text(b, R, 13, cx + 72, cy + 58, 'Таймер на 5 минут, 10:14', DIM)
    TK.button(b, cx + cw - 110, cy + ch - 42, 96, 'Стоп', 'normal', False, default=True)
    TK.button(b, cx + cw - 230, cy + ch - 42, 110, 'Ещё 1 мин', 'normal', False)
    return b


# ------------------------------------------------------------------ icons
def clock_icon(var, n):
    S = 8
    if var == 'A':
        return OD.prog_icon('clock', n)
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    if var == 'B':
        d.ellipse(P(2, 2, 30, 30), fill=(250, 250, 252, 255), outline=OL, width=int(1.4 * S))
        for k in range(12):
            a = math.radians(k * 30)
            r0, r1 = 12.0, 10.0 if k % 3 else 9.0
            d.line(P(16 + r0 * math.sin(a), 16 - r0 * math.cos(a), 16 + r1 * math.sin(a), 16 - r1 * math.cos(a)), fill=OL, width=int(1.0 * S))
        d.line(P(16, 16, 16, 7.5), fill=OL, width=int(1.8 * S))
        d.line(P(16, 16, 22, 19), fill=OL, width=int(1.8 * S))
        d.line(P(16, 18, 16, 6), fill=(210, 50, 40, 255), width=int(0.7 * S))
        d.ellipse(P(14.6, 14.6, 17.4, 17.4), fill=(210, 50, 40, 255))
    else:   # C: a stopwatch, the accent
        d.rounded_rectangle(P(13, 1, 19, 4.5), radius=1 * S, fill=(72, 78, 90, 255), outline=OL, width=int(0.8 * S))
        d.ellipse(P(3, 5, 29, 31), fill=ACC + (255,), outline=OL, width=int(1.4 * S))
        d.ellipse(P(6.5, 8.5, 25.5, 27.5), fill=(250, 250, 252, 255))
        d.pieslice(P(6.5, 8.5, 25.5, 27.5), -90, 30, fill=(196, 214, 240, 255))
        d.line(P(16, 18, 16, 10.5), fill=OL, width=int(1.6 * S))
        d.line(P(16, 18, 21, 21), fill=OL, width=int(1.6 * S))
        d.ellipse(P(14.8, 16.8, 17.2, 19.2), fill=OL)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 330, 'Значок «Часы»', True, ('close',))
    names = {'A': 'A: как сейчас (О4)', 'B': 'B: циферблат, плоский', 'C': 'C: секундомер, синий'}
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 180
        DS.put(b, clock_icon(var, 48), x + 40, cy + 30)
        DS.put(b, clock_icon(var, 24), x + 100, cy + 42)
        DS.put(b, clock_icon(var, 16), x + 132, cy + 46)
        FR.text(b, R, 12, x, cy + 104, names[var], TXT)
    TK.label(b, cx + 30, cy + 160, 'В «Программах» рядом с Калькулятором и Блокнотом:')
    row = [('files', 'Файлы'), ('term', 'Терминал')]
    for k, (kind, nm) in enumerate(row):
        DS.put(b, OD.prog_icon(kind, 48), cx + 40 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 40 + k * 100 + 24 - FR.width(R, 12, nm) // 2, cy + 252, nm, TXT)
    for k, var in enumerate('ABC'):
        DS.put(b, clock_icon(var, 48), cx + 240 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 240 + k * 100 + 24 - FR.width(R, 12, var) // 2, cy + 252, var, TXT)
    return b


def main():
    OD.sheet('Б1.3: «Часы» (800×600, 1:1)',
             [('A: Часы — стрелочные, дата, пояс', cell_a()),
              ('B: Часы — цифровые; меню «Вид»', cell_b()),
              ('C: Секундомер — круги (лучший / худший)', cell_c()),
              ('D: Таймер — установка, быстрые, звук', cell_d()),
              ('E: Таймер идёт; конец — сообщение и звук', cell_e()),
              ('F: значок, три варианта', cell_f())],
             ['Окно одно, 340×440, три вкладки (F1 / F2 / F3); размер не меняется; вид, вкладка и таймер — в /disk/System/Settings/clock.cfg.',
              'Стрелочные: циферблат рисуется один раз, стрелки — программой со сглаживанием (ARGB4444 + mv_blend), раз в секунду только они.',
              'Крупные цифры 56 px — новая таблица только 0–9 : , (сгенерирована, как шрифты ОС), цифры одной ширины — время не «прыгает».',
              'Секундомер: Пробел — старт / стоп, Enter — круг, Esc — сброс (на стопе); десятые доли; до 99 кругов, список прокручивается.',
              'Таймер: до 23:59:59; звук — новые WAV в /System/Sounds (Звонок, Колокольчик, Гонг — синтез скриптом, как звуки О7.2), повтор до «Стоп».',
              'Закрыть окно при идущем таймере — вопрос «Таймер идёт. Закрыть?»; будильника нет (нужен фоновый процесс — позже).',
              'Предлагаю значок B (плоский циферблат, в одном стиле с Калькулятором и Блокнотом).'],
             'b13-clock.png')


if __name__ == '__main__':
    main()
