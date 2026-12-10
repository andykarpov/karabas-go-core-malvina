#!/usr/bin/env python3
"""Б1.1 sketch for approval: «Калькулятор», three modes, in the approved look (o6_desk.py's desktop, toolkit B):
    b11-calc.png   A: обычный; B: инженерный; C: для программиста; D: menu «Вид» and the history; E: icon variants
    python3 docs/sketches/b11_calc.py  ->  docs/sketches/b11-calc.png
    python3 docs/sketches/b11_calc.py --icon A|B|C  ->  sdk/apps/calc/icon.png (after the choice)
Fonts: only those of the OS (sdk/fonts: Liberation Sans 10..24, Mono 13 / 16)."""
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_dock_small as DS  # noqa: E402

R, B = FR.REG, FR.BOLD
MONO = FR.L + 'LiberationMono-Regular.ttf'
MONOB = FR.L + 'LiberationMono-Bold.ttf'
TXT, OFF, ACC, ACC_L, PAGE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE
DIM = (100, 106, 116)
WHITE = (255, 255, 255)
MENUS = ('Правка', 'Вид', 'Справка')

_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    """FR.window writes sample lines into a window's page (they run past a narrow window): not here"""
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample


# ------------------------------------------------------------------ keys
def key(b, x, y, w, h, text, kind='num', state='normal', font=None, px=16):
    """a calculator key: num (white), op (light grey-blue), fn (grey), eq (accent), off (disabled)"""
    tops = {'num': ((255, 255, 255), (238, 240, 244)), 'op': ((236, 240, 247), (219, 226, 237)),
            'fn': ((242, 243, 245), (226, 229, 234)), 'eq': (ACC_L, ACC), 'off': ((243, 244, 246), (238, 239, 241)),
            'on': ((196, 210, 232), (172, 192, 222))}
    top, bot = tops[kind]
    if state == 'hover' and kind != 'off':
        top, bot = (252, 253, 255), (222, 231, 245)
    if state == 'pressed':
        top, bot = (196, 204, 216), (212, 218, 228)
    TK.box(b, x, y, w, h, top, bot, True)
    TK.frame(b, x, y, w, h, (36, 56, 92) if kind == 'eq' else (200, 204, 210) if kind == 'off' else TK.LINE)
    f = font or (B if kind in ('eq',) else R)
    tw = FR.width(f, px, text)
    col = WHITE if kind == 'eq' else OFF if kind == 'off' else TXT
    FR.text(b, f, px, x + (w - tw) // 2, y + h // 2 + px * 5 // 14, text, col)


def grid(b, x, y, rows, kw, kh, gap=4, px=16, states=None):
    for r, row in enumerate(rows):
        for c, k in enumerate(row):
            if k is None:
                continue
            text, kind = (k if isinstance(k, tuple) else (k, 'num'))
            st = (states or {}).get((r, c), 'normal')
            key(b, x + c * (kw + gap), y + r * (kh + gap), kw, kh, text, kind, st, px=px)


def display(b, x, y, w, h, expr, result, px=24):
    TK.rect(b, x, y, w, h, WHITE)
    TK.frame(b, x, y, w, h, TK.LINE, cut=False)
    ew = FR.width(R, 13, expr)
    FR.text(b, R, 13, x + w - 10 - ew, y + 20, expr, DIM)
    rw = FR.width(B, px, result)
    FR.text(b, B, px, x + w - 10 - rw, y + h - 12, result, TXT)


def mem_row(b, x, y, w, items, active=None):
    """the memory / mode strip: small flat text keys"""
    kw = (w - 4 * (len(items) - 1)) // len(items)
    for k, s in enumerate(items):
        kind = 'on' if s == active else 'fn'
        key(b, x + k * (kw + 4), y, kw, 24, s, kind, px=12)


NORMAL = [[('%', 'fn'), ('CE', 'fn'), ('C', 'fn'), ('←', 'fn')],
          [('1/x', 'fn'), ('x²', 'fn'), ('√x', 'fn'), ('÷', 'op')],
          ['7', '8', '9', ('×', 'op')],
          ['4', '5', '6', ('−', 'op')],
          ['1', '2', '3', ('+', 'op')],
          [('±', 'fn'), '0', ',', ('=', 'eq')]]


def calc_normal(b, x, y, title='Калькулятор', hover=None):
    kw, kh, g = 58, 40, 4
    cw = 4 * kw + 3 * g + 16
    ch = 72 + 8 + 24 + 8 + 6 * kh + 5 * g + 16
    cx, cy, _, _ = OD.win(b, x, y, cw + 2, ch + 26, title, True, ('min', 'close'))
    display(b, cx + 8, cy + 8, cw - 16, 72, '125 × 8 =', '1 000')
    mem_row(b, cx + 8, cy + 88, cw - 16, ('MC', 'MR', 'M+', 'M−', 'MS'))
    grid(b, cx + 8, cy + 120, NORMAL, kw, kh, g, states=hover)
    return cx, cy, cw, ch


ENG_FN = [[('2nd', 'fn'), ('π', 'fn'), ('e', 'fn'), ('(', 'fn'), (')', 'fn')],
          [('sin', 'fn'), ('cos', 'fn'), ('tan', 'fn'), ('n!', 'fn'), ('mod', 'fn')],
          [('x²', 'fn'), ('x³', 'fn'), ('xʸ', 'fn'), ('|x|', 'fn'), ('Exp', 'fn')],
          [('√x', 'fn'), ('³√x', 'fn'), ('ʸ√x', 'fn'), ('1/x', 'fn'), ('int', 'fn')],
          [('10ˣ', 'fn'), ('log', 'fn'), ('eˣ', 'fn'), ('ln', 'fn'), ('log₂', 'fn')]]
ENG_NUM = [[('CE', 'fn'), ('C', 'fn'), ('←', 'fn'), ('÷', 'op')],
           ['7', '8', '9', ('×', 'op')],
           ['4', '5', '6', ('−', 'op')],
           ['1', '2', '3', ('+', 'op')],
           [('±', 'fn'), '0', ',', ('=', 'eq')],
           [None, None, None, None]]


def calc_eng(b, x, y):
    kw, kh, g = 54, 36, 4
    cw = 9 * kw + 8 * g + 12 + 16
    ch = 72 + 8 + 24 + 8 + 5 * kh + 4 * g + 16
    cx, cy, _, _ = OD.win(b, x, y, cw + 2, ch + 26, 'Калькулятор — инженерный', True, ('min', 'close'))
    display(b, cx + 8, cy + 8, cw - 16, 72, 'sin(30) + 2 ^ 10 =', '1 024,5')
    # degrees / radians and memory on one strip
    key(b, cx + 8, cy + 88, 50, 24, 'DEG', 'on', px=12)
    key(b, cx + 62, cy + 88, 50, 24, 'RAD', 'fn', px=12)
    key(b, cx + 116, cy + 88, 50, 24, 'GRAD', 'fn', px=12)
    mem_row(b, cx + 8 + 5 * (kw + g) + 12, cy + 88, 4 * kw + 3 * g, ('MC', 'MR', 'M+', 'M−', 'MS'))
    grid(b, cx + 8, cy + 120, ENG_FN, kw, kh, g, px=14)
    grid(b, cx + 8 + 5 * (kw + g) + 12, cy + 120, ENG_NUM[:5], kw, kh, g)
    TK.rect(b, cx + 8 + 5 * (kw + g) + 4, cy + 120, 1, 5 * kh + 4 * g, (214, 218, 224))
    return cx, cy, cw, ch


PROG_KEYS = [[('A', 'num'), ('<<', 'fn'), ('>>', 'fn'), ('CE', 'fn'), ('←', 'fn')],
             [('B', 'num'), ('AND', 'fn'), ('OR', 'fn'), ('XOR', 'fn'), ('÷', 'op')],
             [('C', 'num'), '7', '8', '9', ('×', 'op')],
             [('D', 'num'), '4', '5', '6', ('−', 'op')],
             [('E', 'num'), '1', '2', '3', ('+', 'op')],
             [('F', 'num'), ('NOT', 'fn'), '0', ('mod', 'fn'), ('=', 'eq')]]


def prog_keys(base):
    """digits a base does not have are disabled"""
    ok = {'HEX': '0123456789ABCDEF', 'DEC': '0123456789', 'OCT': '01234567', 'BIN': '01'}[base]
    out = []
    for row in PROG_KEYS:
        r = []
        for k in row:
            t, kind = k if isinstance(k, tuple) else (k, 'num')
            if len(t) == 1 and t in '0123456789ABCDEF' and t not in ok:
                kind = 'off'
            r.append((t, kind))
        out.append(r)
    return out


def calc_prog(b, x, y, base='HEX'):
    kw, kh, g = 54, 34, 4
    cw = 5 * kw + 4 * g + 16 + 264
    ch = 396
    cx, cy, _, _ = OD.win(b, x, y, cw + 2, ch + 26, 'Калькулятор — программист', True, ('min', 'close'))
    v = 0xBEEF
    TK.rect(b, cx + 8, cy + 8, cw - 16, 108, WHITE)
    TK.frame(b, cx + 8, cy + 8, cw - 16, 108, TK.LINE, cut=False)
    FR.text(b, R, 13, cx + cw - 18 - FR.width(R, 13, '0xBE00 OR 0xEF ='), cy + 26, '0xBE00 OR 0xEF =', DIM)
    s = 'BEEF'
    FR.text(b, B, 24, cx + cw - 18 - FR.width(B, 24, s), cy + 56, s, TXT)
    rows = [('HEX', 'BEEF'), ('DEC', '48 879'), ('OCT', '137 357'), ('BIN', '1011 1110 1110 1111')]
    for k, (n, val) in enumerate(rows):
        yy = cy + 70 + k * 11
        col = ACC if n == base else DIM
        FR.text(b, B if n == base else R, 10, cx + 18, yy + 9, n, col)
        FR.text(b, MONO, 10, cx + 52, yy + 9, val, col)
    # word size and signedness
    yy = cy + 124
    for k, s in enumerate(('8', '16', '32 бита')):
        key(b, cx + 8 + k * 64, yy, 60, 24, s, 'on' if s == '32 бита' else 'fn', px=12)
    key(b, cx + 8 + 3 * 64 + 8, yy, 96, 24, 'со знаком', 'on', px=12)
    # the base switch: radio keys
    for k, s in enumerate(('HEX', 'DEC', 'OCT', 'BIN')):
        key(b, cx + cw - 8 - (4 - k) * 54 + 4, yy, 50, 24, s, 'on' if s == base else 'fn', px=12)
    grid(b, cx + 8, cy + 156, prog_keys(base), kw, kh, g, px=14)
    # the bits: 32 in 4 rows of 8, bit numbers above each byte; a click toggles a bit
    bx, by = cx + 8 + 5 * (kw + g) + 12, cy + 156
    TK.rect(b, bx - 6, by, 1, 6 * kh + 5 * g, (214, 218, 224))
    for r in range(4):
        hi = 31 - r * 8
        FR.text(b, R, 10, bx, by + r * 52 + 10, str(hi), DIM)
        FR.text(b, R, 10, bx + 7 * 30 + 4, by + r * 52 + 10, str(hi - 7), DIM)
        for i in range(8):
            bit = hi - i
            on = (v >> bit) & 1
            xx = bx + i * 30 + (4 if i >= 4 else 0)
            key(b, xx, by + r * 52 + 16, 26, 26, '1' if on else '0', 'on' if on else 'fn', font=MONOB, px=13)
    FR.text(b, R, 11, bx, by + 4 * 52 + 14, 'щелчок по биту — переключить', DIM)
    return cx, cy, cw, ch


# ------------------------------------------------------------------ cells
def cell_a():
    b = OD.desk('Калькулятор', MENUS)
    OD.topbar(b, 'Калькулятор', MENUS)
    OD.dock(b, ['files', 'term', 'settings'], [])
    calc_normal(b, 270, 50, hover={(2, 1): 'hover'})
    return b


def cell_b():
    b = OD.desk('Калькулятор', MENUS)
    OD.topbar(b, 'Калькулятор', MENUS)
    OD.dock(b, ['files', 'term', 'settings'], [])
    calc_eng(b, 120, 70)
    return b


def cell_c():
    b = OD.desk('Калькулятор', MENUS)
    OD.topbar(b, 'Калькулятор', MENUS)
    OD.dock(b, ['files', 'term', 'settings'], [])
    calc_prog(b, 90, 60)
    return b


def cell_d():
    b = OD.desk('Калькулятор', MENUS)
    mx = OD.topbar(b, 'Калькулятор', MENUS, open_menu='Вид')
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = calc_normal(b, 140, 50)
    # the history beside the window: a panel to the right of the keys (Вид → История)
    hx, hy, hw = cx + cw + 10, cy - 25, 200
    cx2, cy2, cw2, ch2 = OD.win(b, hx, hy, hw, ch + 26, 'История', False, ('close',))
    lines = [('125 × 8 =', '1 000'), ('√2 =', '1,414 213 562'), ('1 000 ÷ 3 =', '333,333 333 3'), ('2 ^ 16 =', '65 536')]
    for k, (e, r) in enumerate(lines):
        yy = cy2 + 10 + k * 46
        if k == 0:
            TK.rect(b, cx2 + 4, yy - 4, cw2 - 8, 42, (226, 233, 244))
        FR.text(b, R, 12, cx2 + cw2 - 12 - FR.width(R, 12, e), yy + 12, e, DIM)
        FR.text(b, B, 16, cx2 + cw2 - 12 - FR.width(B, 16, r), yy + 32, r, TXT)
    FR.text(b, R, 11, cx2 + 10, cy2 + ch2 - 12, 'щелчок — вернуть в расчёт', DIM)
    OD.menu(b, mx, 23, [('Обычный', 'Ctrl+1', 'checked'), ('Инженерный', 'Ctrl+2', 'hover'),
                        ('Программист', 'Ctrl+3', 'normal'), None, ('История', 'Ctrl+H', 'normal'),
                        ('Разделять разряды', '', 'checked')], w=220)
    return b


# ------------------------------------------------------------------ icons
OL_ = (20, 24, 30, 255)


def calc_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    body = {'A': (72, 78, 90, 255), 'B': (236, 238, 242, 255), 'C': (60, 90, 140, 255)}[var]
    d.rounded_rectangle(P(6, 2, 26, 30), radius=3 * S, fill=body, outline=OL_, width=int(1.2 * S))
    d.rounded_rectangle(P(8.5, 4.5, 23.5, 11), radius=1 * S, fill=(214, 232, 210, 255) if var == 'A' else (255, 255, 255, 255),
                        outline=OL_, width=int(0.8 * S))
    d.rectangle(P(16, 7, 21.5, 8.6), fill=(40, 46, 56, 255))
    for r in range(4):
        for c in range(3):
            x, y = 9 + c * 5, 13.5 + r * 4
            col = (250, 250, 252, 255)
            if r == 3 and c == 2:
                col = (230, 130, 60, 255) if var != 'C' else (240, 180, 70, 255)
            elif c == 2:
                col = (190, 204, 226, 255) if var != 'C' else (196, 214, 240, 255)
            d.rounded_rectangle(P(x, y, x + 4, y + 3), radius=0.6 * S, fill=col, outline=OL_, width=int(0.6 * S))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_e():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 330, 'Значок «Калькулятор»', True, ('close',))
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 180
        name = {'A': 'A: тёмный, зелёный экран', 'B': 'B: светлый, белый экран', 'C': 'C: синий, как акцент'}[var]
        DS.put(b, calc_icon(var, 48), x + 40, cy + 30)
        DS.put(b, calc_icon(var, 24), x + 100, cy + 42)
        DS.put(b, calc_icon(var, 16), x + 132, cy + 46)
        FR.text(b, R, 12, x, cy + 104, name, TXT)
    TK.label(b, cx + 30, cy + 160, 'В «Программах» рядом с Файлами и Терминалом:')
    row = [('files', 'Файлы'), ('term', 'Терминал')]
    for k, (kind, nm) in enumerate(row):
        DS.put(b, OD.prog_icon(kind, 48), cx + 40 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 40 + k * 100 + 24 - FR.width(R, 12, nm) // 2, cy + 252, nm, TXT)
    for k, var in enumerate('ABC'):
        DS.put(b, calc_icon(var, 48), cx + 240 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 240 + k * 100 + 24 - FR.width(R, 12, var) // 2, cy + 252, var, TXT)
    return b


def main():
    OD.sheet('Б1.1: «Калькулятор», три режима (800×600, 1:1)',
             [('A: обычный — строка выражения и результат, память, клавиши 58×40', cell_a()),
              ('B: инженерный — функции слева (2nd — обратные), DEG / RAD / GRAD', cell_b()),
              ('C: программист — HEX / DEC / OCT / BIN сразу, разрядность, биты щелчком', cell_c()),
              ('D: меню «Вид» (режим, история, разделять разряды) и окно «История»', cell_d()),
              ('E: значок, три варианта', cell_e())],
             ['Режим — в меню «Вид» (Ctrl+1/2/3), окно меняет размер под режим и не растягивается; режим и история запоминаются.',
              'Клавиатура: цифры, + − * /, Enter / = — равно, Esc — C, Backspace — ⌫, Ctrl+C / Ctrl+V — результат / число из буфера; в программисте — A..F, &, |, ^, ~, <<, >>.',
              'Числа — double (15 знаков), запятая — по языку системы; ошибка (деление на 0, вне области) — «Ошибка» вместо числа до C.',
              'Инженерный: 2nd (или Shift) — обратные на тех же клавишах: asin acos atan, ʸ√ вместо xʸ, eˣ вместо ln …; int — целая часть.',
              'Программист — целые 8 / 16 / 32 бита со знаком или без; цифры, которых нет в выбранной системе, недоступны.',
              'Шрифты ОС (sdk/tools/mkmvf.py CHARS): добавить π √ ʸ ˣ ₂ (есть в Liberation); ⌫ — стрелкой ←, кубический корень — ³√x.',
              'Предлагаю значок B (светлый — как остальные программы на столе).'],
             'b11-calc.png')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--icon']:
        # icon.png (MVX2) and cicon.h (the About box's 48 x 48, ARGB4444), committed
        import numpy as np
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'calc')
        os.makedirs(app, exist_ok=True)
        im = calc_icon(sys.argv[2], 48)
        im.save(os.path.join(app, 'icon.png'))
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out = ['/* generated by docs/sketches/b11_calc.py --icon %s (the approved sketch b11-calc.png E): do not edit. ARGB4444. */' % sys.argv[2],
               'static const uint16_t cicon48[48 * 48] = {']
        out += ['\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',' for r in range(48)]
        out.append('};')
        open(os.path.join(app, 'cicon.h'), 'w').write('\n'.join(out) + '\n')
    else:
        main()
