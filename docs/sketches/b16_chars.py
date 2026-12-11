#!/usr/bin/env python3
"""Б1.6 sketch for approval: «Таблица символов», in the approved look (o6_desk.py's desktop, toolkit B):
    b16-chars.png  A: Кириллица, Liberation Sans 16, выбран Ж; B: Псевдографика в Liberation Mono;
                   C: «Перейти» по коду или символу; D: контекстное меню ячейки и «Скопировано»;
                   E: меню «Правка»; F: значок, варианты
    python3 docs/sketches/b16_chars.py  ->  docs/sketches/b16-chars.png
    python3 docs/sketches/b16_chars.py --icon B  ->  sdk/apps/charmap/icon.png, cicon.h (B chosen 2026-12-11)
No new OS-API: the characters of a font come from its .mvf file (the glyph table, sdk/tools/mkmvf.py), the glyphs are
drawn by mv_text, the copy is mv_clip_put("text/plain;charset=utf-8")."""
import os
import sys
import unicodedata
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_desk as DK     # noqa: E402

R, B = FR.REG, FR.BOLD
L = '/usr/share/fonts/truetype/liberation/'
FONTS = {('Sans', 'Обычный'): L + 'LiberationSans-Regular.ttf', ('Sans', 'Жирный'): L + 'LiberationSans-Bold.ttf',
         ('Sans', 'Наклонный'): L + 'LiberationSans-Italic.ttf', ('Mono', 'Обычный'): L + 'LiberationMono-Regular.ttf'}
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
DIM = (100, 106, 116)
GRID = (226, 229, 234)
MENUS = ('Файл', 'Правка', 'Вид', 'Справка')
WX, WY, WW, WH = 70, 34, 660, 500
CELL, COLS = 28, 16

# the groups: as mkmvf.py's list
GROUPS = [('Все символы', None),
          ('Латиница', list(range(0x20, 0x7F))),
          ('Латиница-1', list(range(0xA0, 0x100))),
          ('Латиница расш.', list(range(0x100, 0x180))),
          ('Кириллица', list(range(0x400, 0x460)) + [0x490, 0x491]),
          ('Знаки', list(range(0x2010, 0x2028)) + [0x2030, 0x2039, 0x203A, 0x20AC, 0x2116, 0x2122, 0x3C0, 0x2B8, 0x2E3, 0x2082]),
          ('Стрелки, математика', list(range(0x2190, 0x2196)) + [0x2212, 0x221A, 0x221E, 0x2260, 0x2264, 0x2265]),
          ('Псевдографика', list(range(0x2500, 0x25A0)))]

import struct  # noqa: E402


def mvf_cps(name):
    """the characters of a system font file, as the program reads them (the glyph table of sdk/fonts/*.mvf)"""
    d = open(os.path.join(HERE, '..', '..', 'sdk', 'fonts', name), 'rb').read()
    n = struct.unpack('>H', d[18:20])[0]
    return set(struct.unpack('>I', d[64 + 20 * i:68 + 20 * i])[0] for i in range(n))


HAS = mvf_cps('LiberationSans-16.mvf')
GROUPS = [(n, cs if cs is None else [c for c in cs if c in HAS]) for n, cs in GROUPS]
_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample
_prog_icon = OD.prog_icon


def _prog_icon_ch(kind, n):
    if kind == 'chars':
        return ch_icon('B', n)     # chosen 2026-12-11
    p = os.path.join(HERE, '..', '..', 'sdk', 'apps', kind, 'icon.png')
    if kind in ('notepad', 'calc') and os.path.exists(p):
        return DS.to4444(Image.open(p).convert('RGBA').resize((n, n), Image.LANCZOS))
    return _prog_icon(kind, n)


OD.prog_icon = _prog_icon_ch


def rtext(b, font, px, rx, y, s, col):
    FR.text(b, font, px, rx - FR.width(font, px, s), y, s, col)


def ctext(b, font, px, cx, y, s, col):
    FR.text(b, font, px, cx - FR.width(font, px, s) // 2, y, s, col)


def base(group, font=('Sans', 'Обычный'), size='16'):
    b = OD.desk('Таблица символов', MENUS)
    OD.dock(b, ['files', 'term', 'settings'], ['files', 'term', 'notepad', 'chars'])
    cx, cy, cw, ch = OD.win(b, WX, WY, WW, WH, 'Таблица символов', True)
    # the font row
    TK.label(b, cx + 12, cy + 26, 'Шрифт:')
    OD.drop(b, cx + 62, cy + 10, 170, 'Liberation ' + font[0])
    OD.drop(b, cx + 238, cy + 10, 120, font[1])
    OD.drop(b, cx + 364, cy + 10, 70, size)
    return b, (cx, cy, cw, ch)


def finish(b, open_menu=None):
    return OD.topbar(b, 'Таблица символов', MENUS, open_menu=open_menu)


def sidebar(b, x, y, w, h, sel):
    TK.rect(b, x, y, w, h, (244, 245, 247))
    TK.frame(b, x, y, w, h, LINE, cut=False)
    for k, (n, _) in enumerate(GROUPS):
        yy = y + 4 + 24 * k
        if k == sel:
            TK.rect(b, x + 3, yy, w - 6, 22, ACC)
        TK.label(b, x + 10, yy + 16, n, WHITE if k == sel else TXT)


def cps_of(g):
    if GROUPS[g][1] is None:
        return [c for _, cs in GROUPS[1:] for c in cs]
    return GROUPS[g][1]


def grid(b, x, y, rows, cps, sel, font, px, top=0, missing=(), marks=()):
    """16 columns of 28 x 28 cells; the selected one blue; a character the font has not: an empty grey cell"""
    w = COLS * CELL + 1
    TK.rect(b, x, y, w + 15, rows * CELL + 1, WHITE)
    for k in range(rows * COLS):
        i = top * COLS + k
        if i >= len(cps):
            break
        cx, cy = x + (k % COLS) * CELL, y + (k // COLS) * CELL
        cp = cps[i]
        if i == sel:
            TK.rect(b, cx + 1, cy + 1, CELL - 1, CELL - 1, ACC)
        elif cp in marks:
            TK.rect(b, cx + 1, cy + 1, CELL - 1, CELL - 1, (255, 236, 170))
        if cp in missing:
            TK.rect(b, cx + 1, cy + 1, CELL - 1, CELL - 1, (238, 239, 242))
            continue
        ch = chr(cp)
        if cp == 0x20:
            ch = '␣'
            ctext(b, R, 12, cx + CELL // 2, cy + 19, ch, WHITE if i == sel else OFF)
            continue
        ctext(b, font, px, cx + CELL // 2, cy + 6 + px, ch, WHITE if i == sel else TXT)
    for c in range(COLS + 1):
        TK.rect(b, x + c * CELL, y, 1, rows * CELL + 1, GRID)
    for r in range(rows + 1):
        TK.rect(b, x, y + r * CELL, w, 1, GRID)
    TK.scrollbar(b, x + w, y, rows * CELL + 1, 2 + top * 6, 60, True)
    TK.frame(b, x, y, w + 15, rows * CELL + 1, LINE, cut=False)


def utf8(cp):
    return ' '.join('%02X' % v for v in chr(cp).encode('utf-8'))


def info(b, x, y, w, cp, font, group):
    """the selected character: the glyph at 24 px, x4 by pixels (a loupe), its code, UTF-8, the name"""
    TK.rect(b, x, y, 100, 100, WHITE)
    TK.frame(b, x, y, 100, 100, LINE, cut=False)
    # the glyph at 24 px drawn as the machine draws it, then x3 by pixels
    import numpy as np
    buf = np.full((32, 32, 3), 255, dtype=b.dtype)
    _text(buf, font, 24, 16 - FR.width(font, 24, chr(cp)) // 2, 25, chr(cp), TXT)
    big = np.repeat(np.repeat(buf, 3, axis=0), 3, axis=1)
    b[y + 2:y + 98, x + 2:x + 98] = big[:96, :96]
    tx = x + 116
    FR.text(b, B, 20, tx, y + 22, 'U+%04X' % cp, TXT)
    FR.text(b, R, 13, tx + 96, y + 21, '·  %s' % group, DIM)
    name = unicodedata.name(chr(cp), '')
    FR.text(b, R, 13, tx, y + 46, name, TXT)
    FR.text(b, R, 13, tx, y + 68, 'UTF-8: %s   ·   десятичный: %d   ·   HTML: &#%d;' % (utf8(cp), cp, cp), DIM)
    FR.text(b, R, 12, tx, y + 90, 'Двойной щелчок или Enter — в строку; Ctrl+C — копировать символ', OFF)


def copy_row(b, x, y, w, text, state='normal'):
    TK.label(b, x, y + 17, 'Строка:')
    TK.field(b, x + 56, y, w - 56 - 220, text, state)
    TK.button(b, x + w - 210, y, 100, 'Очистить', 'normal', False)
    TK.button(b, x + w - 104, y, 104, 'Копировать', 'normal', False, default=True)


def layout(b, cx, cy, cw, ch, g, sel, font, px, line, top=0, missing=(), marks=(), status=None):
    sidebar(b, cx + 10, cy + 44, 150, 9 * CELL + 1, g)
    cps = cps_of(g)
    grid(b, cx + 168, cy + 44, 9, cps, sel, font, px, top=top, missing=missing, marks=marks)
    info(b, cx + 10, cy + 44 + 9 * CELL + 12, cw - 20, cps[sel], font, GROUPS[g][0] if g else group_of(cps[sel]))
    copy_row(b, cx + 10, cy + ch - 62, cw - 20, line)
    OD.status(b, cx, cy + ch - 24, cw, status or '%s · символов: %d · Liberation %s, %s px' % (
        GROUPS[g][0], len(cps), 'Sans' if 'Sans' in font else 'Mono', px))


def group_of(cp):
    for n, cs in GROUPS[1:]:
        if cp in cs:
            return n
    return ''


def cell_a():
    b, (cx, cy, cw, ch) = base(4)
    layout(b, cx, cy, cw, ch, 4, 0x16, FONTS[('Sans', 'Обычный')], 16, 'Жёлтый ')
    finish(b)
    return b


def cell_b():
    b, (cx, cy, cw, ch) = base(7, ('Mono', 'Обычный'), '16')
    layout(b, cx, cy, cw, ch, 7, cps_of(7).index(0x256C), FONTS[('Mono', 'Обычный')], 16, '╔══╗ ║  ║ ╚══╝')
    finish(b)
    return b


def cell_c():
    b, (cx, cy, cw, ch) = base(0)
    cps = cps_of(0)
    sel = cps.index(0x2192)
    layout(b, cx, cy, cw, ch, 0, sel, FONTS[('Sans', 'Обычный')], 16, 'Жёлтый ', top=sel // COLS - 4,
           status='Найдено: U+2192 «→» в группе «Стрелки, математика»')
    # the go-to box over the font row
    TK.label(b, cx + 452, cy + 26, 'Перейти:')
    TK.field(b, cx + 512, cy + 10, 126, '2192', 'focus')
    finish(b)
    return b


def cell_d():
    b, (cx, cy, cw, ch) = base(4)
    layout(b, cx, cy, cw, ch, 4, 0x16, FONTS[('Sans', 'Обычный')], 16, 'Жёлтый ',
           status='Скопировано: «Жёлтый» (6 символов, 12 байт)')
    mx = cx + 168 + 7 * CELL + 14
    my = cy + 44 + CELL + 18
    OD.menu(b, mx, my, [('Копировать символ', 'Ctrl+C', 'hover'), ('Добавить в строку', 'Enter', 'normal'),
                        None, ('Копировать код U+0416', '', 'normal'), ('Копировать как &#1046;', '', 'normal')], w=250)
    finish(b)
    return b


def cell_e():
    b, (cx, cy, cw, ch) = base(2)
    cps = cps_of(2)
    layout(b, cx, cy, cw, ch, 2, cps.index(0xE9), FONTS[('Sans', 'Обычный')], 16, 'café ')
    OD.menu(b, WX + 1 + 52, 24, [('Копировать символ', 'Ctrl+C', 'normal'), ('Копировать строку', 'Ctrl+Shift+C', 'hover'),
                                 ('Очистить строку', '', 'normal'), None, ('Перейти…', 'Ctrl+F', 'normal')], w=270)
    finish(b, open_menu='Правка')
    return b


# ------------------------------------------------------------------ F: the icon
def ch_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    from PIL import ImageFont
    if var == 'A':      # a sheet with a grid, Ж and Ω in it
        d.rounded_rectangle(P(3, 3, 29, 29), radius=2.5 * S, fill=(250, 250, 252, 255), outline=OL, width=int(1.2 * S))
        for g in (11.5, 20.5):
            d.line(P(g, 4, g, 28), fill=(170, 178, 190, 255), width=int(0.7 * S))
            d.line(P(4, g, 28, g), fill=(170, 178, 190, 255), width=int(0.7 * S))
        d.rectangle(P(12, 12, 20, 20), fill=(70, 102, 156, 255))
        f = ImageFont.truetype(L + 'LiberationSans-Bold.ttf', 7 * S)
        d.text((16 * S, 16.3 * S), 'Ж', font=f, fill=(255, 255, 255, 255), anchor='mm')
        f2 = ImageFont.truetype(L + 'LiberationSans-Regular.ttf', 6 * S)
        for (cx, cy, s) in ((7.5, 8, 'a'), (16, 8, 'Ω'), (24.5, 8, '→'), (7.5, 16.3, 'б'), (24.5, 16.3, '€'), (16, 24.5, '©')):
            d.text((cx * S, cy * S), s, font=f2, fill=OL, anchor='mm')
    elif var == 'B':    # a key cap with Ω
        d.rounded_rectangle(P(3, 5, 29, 29), radius=4 * S, fill=(200, 205, 214, 255), outline=OL, width=int(1.2 * S))
        d.rounded_rectangle(P(6, 6, 26, 24), radius=3 * S, fill=(250, 250, 252, 255))
        f = ImageFont.truetype(L + 'LiberationSans-Regular.ttf', 15 * S)
        d.text((16 * S, 15 * S), 'Ω', font=f, fill=(70, 102, 156, 255), anchor='mm')
    else:               # Aa under a loupe
        f = ImageFont.truetype(L + 'LiberationSans-Bold.ttf', 15 * S)
        d.text((12 * S, 13 * S), 'Аб', font=f, fill=OL, anchor='mm')
        d.ellipse(P(13, 13, 27, 27), fill=(220, 232, 250, 200), outline=OL, width=int(1.6 * S))
        d.line(P(25, 25, 30, 30), fill=OL, width=int(2.6 * S))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 330, 'Значок «Таблица символов»', True, ('close',))
    names = {'A': 'A: сетка, выбран Ж', 'B': 'B: клавиша с Ω', 'C': 'C: «Аб» под лупой'}
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 180
        DS.put(b, ch_icon(var, 48), x + 40, cy + 30)
        DS.put(b, ch_icon(var, 24), x + 100, cy + 42)
        DS.put(b, ch_icon(var, 16), x + 132, cy + 46)
        FR.text(b, R, 12, x, cy + 104, names[var], TXT)
    TK.label(b, cx + 30, cy + 160, 'В «Программах» рядом с Блокнотом и Калькулятором:')
    for k, kind in enumerate(('notepad', 'calc')):
        DS.put(b, OD.prog_icon(kind, 48), cx + 40 + k * 100, cy + 186)
    for k, var in enumerate('ABC'):
        DS.put(b, ch_icon(var, 48), cx + 240 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 240 + k * 100 + 24 - FR.width(R, 12, var) // 2, cy + 252, var, TXT)
    return b


def main():
    OD.sheet('Б1.6: «Таблица символов» (800×600, 1:1)',
             [('A: Кириллица, Liberation Sans 16, выбран Ж; в строке «Жёлтый »', cell_a()),
              ('B: Псевдографика в Liberation Mono (рамки для терминала)', cell_b()),
              ('C: «Перейти» (Ctrl+F): код 2192, U+2192 или сам символ', cell_c()),
              ('D: правая кнопка по клетке; строка скопирована', cell_d()),
              ('E: Латиница-1, меню «Правка»', cell_e()),
              ('F: значок, три варианта', cell_f())],
             ['Окно 660×500, размер меняется (сетка добавляет столбцы и строки). Шрифт: семейство, начертание, размер — из файлов /disk/System/Fonts.',
              'Символы шрифта — из таблицы глифов его файла .mvf (как его пишет mkmvf.py), рисует их mv_text: нового OS-API не нужно.',
              'Группы — по кодам; в каждом системном шрифте одни и те же 505–506 символов (псевдографики 48: одинарные и двойные рамки, блоки).',
              'Справа от лупы: код, имя символа по Unicode (английское, как в стандарте; таблица имён ~12 КБ в программе), UTF-8, десятичный, HTML.',
              'Лупа — глиф в 24 px, увеличенный в 4 раза по пикселям: видно, как его рисует машина.',
              'Выбор: мышь, стрелки, PgUp/PgDn, Home/End; набранная буква — переход к ней. Enter или двойной щелчок — символ в строку.',
              '«Копировать» — строка в буфер обмена (mv_clip_put, text/plain utf-8); Ctrl+C без строки — один выбранный символ.',
              'Шрифт, группа и строка запоминаются в /disk/System/Settings/chars.cfg.'],
             'b16-chars.png')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--icon']:
        # icon.png (MVX2) and cicon.h (the About box's 48 x 48, ARGB4444), committed
        import numpy as np
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'charmap')
        os.makedirs(app, exist_ok=True)
        im = ch_icon(sys.argv[2], 48)
        im.save(os.path.join(app, 'icon.png'))
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out = ['/* generated by docs/sketches/b16_chars.py --icon %s (the approved sketch b16-chars.png F): do not edit. ARGB4444. */' % sys.argv[2],
               'static const uint16_t cicon48[48 * 48] = {']
        out += ['\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',' for r in range(48)]
        out.append('};')
        open(os.path.join(app, 'cicon.h'), 'w').write('\n'.join(out) + '\n')
    else:
        main()
