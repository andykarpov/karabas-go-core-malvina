#!/usr/bin/env python3
"""Б1.7 sketch for approval: «Снимок экрана», in the approved look (o6_desk.py's desktop, toolkit B):
    b17-shot.png  A: the window (what, delay, pointer, folder, format); B: «Окно» - a click on a window;
                  C: «Область» - a rectangle on the frozen screen; D: the picture taken (saved, open, again);
                  E: PrtSc keys, the menus; F: the icon, variants
    python3 docs/sketches/b17_shot.py  ->  docs/sketches/b17-shot.png
    python3 docs/sketches/b17_shot.py --icon B  ->  sdk/apps/screenshot/icon.png, sicon.h (B chosen 2026-12-11)
The screen behind is the approved Б1.6 sketch's picture (b16_chars.cell_a) with the Calculator's window over it.
Needs OS-API (for approval): wm 30 mv_screen_grab, wm 31 mv_win_at, PrtSc keys in wm (the notes of the sheet)."""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import b16_chars as CM      # noqa: E402
import o6_desk as OD        # noqa: E402
import o4_frame as FR       # noqa: E402
import o4_toolkit as TK     # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_cursor as CU      # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
DIM = (100, 106, 116)
MENUS = ('Файл', 'Правка', 'Справка')
NAME = 'Снимок 2026-12-11 15-20-04.png'
L = '/usr/share/fonts/truetype/liberation/'


def cursor(b, x, y):
    s = CU.sprite(CU.arrow, (255, 255, 255), (0, 0, 0)).astype(np.int32)
    al = s[..., 3:4]
    h, w = 32, 32
    b[y:y + h, x:x + w] = (b[y:y + h, x:x + w] * (255 - al) + s[..., :3] * al) // 255


def behind(prog='Таблица символов', menus=CM.MENUS, dock_extra=()):
    """the screen as the user has it: Таблица символов, the Calculator over it (both from their approved sketches)"""
    b = CM.cell_a()
    cx, cy, cw, ch = OD.win(b, 470, 250, 262, 300, 'Калькулятор', False)
    TK.rect(b, cx + 8, cy + 8, cw - 16, 56, WHITE)
    TK.frame(b, cx + 8, cy + 8, cw - 16, 56, LINE, cut=False)
    CM.rtext(b, B, 28, cx + cw - 18, cy + 52, '1 024', TXT)
    keys = ['C', '±', '%', '÷', '7', '8', '9', '×', '4', '5', '6', '−', '1', '2', '3', '+']
    for k, s in enumerate(keys):
        x, y = cx + 8 + (k % 4) * 62, cy + 74 + (k // 4) * 44
        TK.button(b, x, y, 58, s, 'normal', False, default=(s == '+'))
    TK.button(b, cx + 8, cy + 74 + 4 * 44, 120, '0', 'normal', False)
    TK.button(b, cx + 132, cy + 74 + 4 * 44, 58, ',', 'normal', False)
    TK.button(b, cx + 194, cy + 74 + 4 * 44, 58, '=', 'normal', False, default=True)
    return b


def dock(b, running):
    OD.dock(b, ['files', 'term', 'settings'], running)


def shot_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    BL = (70, 102, 156, 255)
    if var == 'A':      # a screen with the corners of a frame on it
        d.rounded_rectangle(P(2, 5, 30, 24), radius=2 * S, fill=(44, 64, 88, 255), outline=OL, width=int(1.2 * S))
        d.rectangle(P(4, 7, 28, 22), fill=(120, 150, 190, 255))
        d.rectangle(P(11, 27, 21, 29), fill=OL)
        d.rectangle(P(15, 24, 17, 27), fill=OL)
        for (x, y, sx, sy) in ((8, 10, 1, 1), (24, 10, -1, 1), (8, 19, 1, -1), (24, 19, -1, -1)):
            d.line(P(x, y, x + 4 * sx, y), fill=(255, 255, 255, 255), width=int(1.4 * S))
            d.line(P(x, y, x, y + 3 * sy), fill=(255, 255, 255, 255), width=int(1.4 * S))
    elif var == 'B':    # a camera
        d.rounded_rectangle(P(2, 9, 30, 27), radius=3 * S, fill=(70, 76, 86, 255), outline=OL, width=int(1.2 * S))
        d.rounded_rectangle(P(10, 5, 22, 11), radius=1.5 * S, fill=(70, 76, 86, 255), outline=OL, width=int(1.2 * S))
        d.ellipse(P(9, 11, 23, 25), fill=(230, 234, 240, 255), outline=OL, width=int(1.2 * S))
        d.ellipse(P(12, 14, 20, 22), fill=BL)
        d.ellipse(P(25, 11.5, 28, 14), fill=(250, 210, 90, 255))
    else:               # a dashed rectangle and a pointer
        for i in range(0, 24, 4):
            d.line(P(3 + i, 4, 5 + i, 4), fill=OL, width=int(1.4 * S))
            d.line(P(3 + i, 22, 5 + i, 22), fill=OL, width=int(1.4 * S))
        for i in range(0, 18, 4):
            d.line(P(3, 4 + i, 3, 6 + i), fill=OL, width=int(1.4 * S))
            d.line(P(27, 4 + i, 27, 6 + i), fill=OL, width=int(1.4 * S))
        d.rectangle(P(5, 6, 25, 20), fill=(200, 220, 245, 255))
        pts = [(18, 14), (18, 30), (22, 26.5), (25, 31.5), (27.3, 30.4), (24.6, 25.4), (29.5, 25.4)]
        d.polygon(P(*sum(pts, ())), fill=(255, 255, 255, 255), outline=OL)
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


_prog_icon = OD.prog_icon


def _prog_icon_shot(kind, n):
    if kind == 'shot':
        return shot_icon('B', n)     # chosen 2026-12-11
    if kind == 'calc':
        p = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'calc', 'icon.png')
        return DS.to4444(Image.open(p).convert('RGBA').resize((n, n), Image.LANCZOS))
    return _prog_icon(kind, n)


OD.prog_icon = _prog_icon_shot

# ------------------------------------------------------------------ A: the window
SX, SY, SW, SH = 150, 110, 380, 316


def shot_win(b, what=0, delay='Нет', pointer=False):
    cx, cy, cw, ch = OD.win(b, SX, SY, SW, SH, 'Снимок экрана', True, ('min', 'close'))
    FR.text(b, B, 13, cx + 14, cy + 24, 'Что снимать', TXT)
    for k, (s, hint) in enumerate((('Весь экран', 'PrtSc'), ('Окно — щёлкнуть по нему', 'Alt+PrtSc'),
                                   ('Область — обвести мышью', 'Shift+PrtSc'))):
        TK.radio(b, cx + 22, cy + 36 + 24 * k, s, k == what)
        CM.rtext(b, R, 12, cx + cw - 16, cy + 51 + 24 * k, hint, OFF)
    TK.rect(b, cx + 14, cy + 116, cw - 28, 1, LINE)
    TK.label(b, cx + 14, cy + 145, 'Задержка:')
    OD.drop(b, cx + 100, cy + 128, 110, delay)
    TK.check(b, cx + 22, cy + 162, 'Мышиный указатель на снимке', pointer)
    TK.label(b, cx + 14, cy + 213, 'Папка:')
    TK.field(b, cx + 100, cy + 196, cw - 100 - 14 - 34, '/disk/Documents/Снимки', 'normal')
    TK.button(b, cx + cw - 44, cy + 196, 30, '…', 'normal', False)
    TK.label(b, cx + 14, cy + 247, 'Формат:')
    OD.drop(b, cx + 100, cy + 230, 90, 'PNG')
    TK.button(b, cx + cw - 124, cy + ch - 40, 110, 'Снять', 'normal', False, default=True)
    return cx, cy, cw, ch


def cell_a():
    b = behind()
    dock(b, ['files', 'term', 'notepad', 'chars', 'calc', 'shot'])
    shot_win(b, 0, '3 с', False)
    OD.topbar(b, 'Снимок экрана', MENUS)
    return b


# ------------------------------------------------------------------ B: a window picked
def darken(b, x, y, w, h, k=0.55):
    b[y:y + h, x:x + w] = (b[y:y + h, x:x + w] * k).astype(b.dtype)


def hint_bar(b, s):
    w = FR.width(R, 13, s) + 28
    x = (800 - w) // 2
    TK.rect(b, x, 36, w, 28, (28, 34, 44))
    TK.frame(b, x, 36, w, 28, (90, 100, 116), cut=False)
    FR.text(b, R, 13, x + 14, 55, s, WHITE)


def cell_b():
    b = behind()
    dock(b, ['files', 'term', 'notepad', 'chars', 'calc', 'shot'])
    OD.topbar(b, 'Таблица символов', CM.MENUS)
    # the frozen screen, everything but the window under the pointer darker
    wx, wy, ww, wh = 470, 250, 262, 300
    keep = b[wy:wy + wh, wx:wx + ww].copy()
    darken(b, 0, 0, 800, 600)
    b[wy:wy + wh, wx:wx + ww] = keep
    for i in range(3):
        TK.frame(b, wx - 1 - i, wy - 1 - i, ww + 2 + 2 * i, wh + 2 + 2 * i, (90, 150, 240), cut=False)
    hint_bar(b, 'Щёлкните по окну: «Калькулятор» 262 × 300   ·   Esc — отмена')
    cursor(b, 560, 300)
    return b


# ------------------------------------------------------------------ C: an area
def cell_c():
    b = behind()
    dock(b, ['files', 'term', 'notepad', 'chars', 'calc', 'shot'])
    OD.topbar(b, 'Таблица символов', CM.MENUS)
    x0, y0, x1, y1 = 238, 78, 560, 330
    keep = b[y0:y1, x0:x1].copy()
    darken(b, 0, 0, 800, 600)
    b[y0:y1, x0:x1] = keep
    TK.frame(b, x0 - 1, y0 - 1, x1 - x0 + 2, y1 - y0 + 2, (90, 150, 240), cut=False)
    for (hx, hy) in ((x0, y0), (x1, y0), (x0, y1), (x1, y1), ((x0 + x1) // 2, y0), ((x0 + x1) // 2, y1),
                     (x0, (y0 + y1) // 2), (x1, (y0 + y1) // 2)):
        TK.rect(b, hx - 3, hy - 3, 7, 7, WHITE)
        TK.frame(b, hx - 3, hy - 3, 7, 7, (90, 150, 240), cut=False)
    s = '%d × %d' % (x1 - x0, y1 - y0)
    w = FR.width(R, 12, s) + 12
    TK.rect(b, x1 - w, y1 + 6, w, 20, (28, 34, 44))
    FR.text(b, R, 12, x1 - w + 6, y1 + 20, s, WHITE)
    hint_bar(b, 'Обведите область мышью; края можно поправить   ·   Enter — снять   ·   Esc — отмена')
    cursor(b, x1 - 1, y1 - 1)
    return b


# ------------------------------------------------------------------ D: the picture taken
def cell_d():
    b = behind()
    shot = b.copy()
    dock(b, ['files', 'term', 'notepad', 'chars', 'calc', 'shot'])
    OD.topbar(shot, 'Таблица символов', CM.MENUS)
    cx, cy, cw, ch = OD.win(b, 110, 60, 580, 452, 'Снимок экрана — ' + NAME, True, ('min', 'close'))
    # the picture reduced to fit (1/2), on a grey field
    TK.rect(b, cx + 10, cy + 10, cw - 20, 320, (228, 230, 234))
    small = np.asarray(Image.fromarray(shot.clip(0, 255).astype(np.uint8)).resize((400, 300), Image.LANCZOS)).astype(b.dtype)
    px, py = cx + (cw - 400) // 2, cy + 20
    b[py:py + 300, px:px + 400] = small
    TK.frame(b, px - 1, py - 1, 402, 302, LINE, cut=False)
    FR.text(b, B, 13, cx + 14, cy + 352, NAME, TXT)
    FR.text(b, R, 13, cx + 14, cy + 372, 'Весь экран, 800 × 600, 74 КБ · сохранён в /disk/Documents/Снимки', DIM)
    TK.button(b, cx + 14, cy + ch - 40, 150, 'Открыть в Рисовалке', 'normal', False)
    TK.button(b, cx + 172, cy + ch - 40, 130, 'Показать в папке', 'normal', False)
    TK.button(b, cx + cw - 134, cy + ch - 40, 120, 'Новый снимок', 'normal', False, default=True)
    OD.topbar(b, 'Снимок экрана', MENUS)
    return b


# ------------------------------------------------------------------ E: the menus
def cell_e():
    b = behind()
    dock(b, ['files', 'term', 'notepad', 'chars', 'calc', 'shot'])
    shot_win(b, 1, 'Нет', True)
    OD.menu(b, 1 + 52 - 52 + 60, 24, [('Снять', 'Enter', 'normal'), ('Весь экран', 'PrtSc', 'normal'),
                                      ('Окно…', 'Alt+PrtSc', 'hover'), ('Область…', 'Shift+PrtSc', 'normal'), None,
                                      ('Открыть папку снимков', '', 'normal'), None, ('Закрыть', 'Ctrl+W', 'normal')], w=260)
    OD.topbar(b, 'Снимок экрана', MENUS, open_menu='Файл')
    return b


# ------------------------------------------------------------------ F: the icon
def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 330, 'Значок «Снимок экрана»', True, ('close',))
    names = {'A': 'A: экран с рамкой', 'B': 'B: фотоаппарат', 'C': 'C: область и указатель'}
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 180
        DS.put(b, shot_icon(var, 48), x + 40, cy + 30)
        DS.put(b, shot_icon(var, 24), x + 100, cy + 42)
        DS.put(b, shot_icon(var, 16), x + 132, cy + 46)
        FR.text(b, R, 12, x, cy + 104, names[var], TXT)
    TK.label(b, cx + 30, cy + 160, 'В «Программах» рядом с Таблицей символов и Калькулятором:')
    DS.put(b, CM.ch_icon('B', 48), cx + 40, cy + 186)
    DS.put(b, OD.prog_icon('calc', 48), cx + 140, cy + 186)
    for k, var in enumerate('ABC'):
        DS.put(b, shot_icon(var, 48), cx + 240 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 240 + k * 100 + 24 - FR.width(R, 12, var) // 2, cy + 252, var, TXT)
    return b


def main():
    OD.sheet('Б1.7: «Снимок экрана» (800×600, 1:1)',
             [('A: окно программы: что снимать, задержка 3 с, папка, формат', cell_a()),
              ('B: «Окно»: экран застыл, окно под указателем выделено; щелчок — снято', cell_b()),
              ('C: «Область»: на застывшем экране обвести мышью; Enter — снято', cell_c()),
              ('D: снято и сохранено: картинка, имя, что дальше', cell_d()),
              ('E: меню «Файл» (клавиши PrtSc работают и без программы)', cell_e()),
              ('F: значок, три варианта', cell_f())],
             ['Снимок — то, что видно на экране: фон, окна с тенями, верхняя полоса, Dock, меню; указатель — по флажку. Своё окно программа прячет до снимка.',
              'PrtSc — весь экран сразу в папку, Alt+PrtSc — активное окно (с рамкой), Shift+PrtSc — область; после снимка — окно D. Задержка: нет, 1, 3, 5, 10 с.',
              'Имя файла: «Снимок ГГГГ-ММ-ДД ЧЧ-ММ-СС.png» (BMP — 24 бита, по выбору). Папка /disk/Documents/Снимки создаётся при первом снимке.',
              '«Открыть в Рисовалке» — mv_app_open Paint.mvx с файлом; «Показать в папке» — Files.mvx с папкой. Настройки — /disk/System/Settings/shot.cfg.',
              'НУЖНО OS-API (на одобрение): (1) wm 30 mv_err_t mv_screen_grab(mv_surface_t *dst, int32_t x, int32_t y, const mv_rect_t *r, uint32_t flags):',
              '    экран внутри r (NULL — весь) в RGB565-поверхность программы с x, y — wm собирает его, как собирает рабочий стол (окна снизу вверх с тенями,',
              '    по формуле железа; ARGB4444 / CLUT8 / прозрачность — тоже), без своих окон вызвавшего; флаг MV_GRAB_CURSOR — с указателем;',
              '    (2) wm 31 mv_err_t mv_win_at(int32_t x, int32_t y, mv_rect_t *outer, char *name, uint32_t size): верхнее окно под точкой экрана (не своё):',
              '    его прямоугольник с рамкой и имя программы — для «Окно» и Alt+PrtSc; (3) wm сам ловит PrtSc / Alt+PrtSc / Shift+PrtSc и запускает',
              '    mv_app_open("/disk/Programs/Screenshot.mvx", "screen" | "window" | "area") — работает в любой программе, без открытого «Снимка».'],
             'b17-shot.png')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--icon']:
        # icon.png (MVX2) and sicon.h (the About box's 48 x 48, ARGB4444), committed
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'screenshot')
        os.makedirs(app, exist_ok=True)
        im = shot_icon(sys.argv[2], 48)
        im.save(os.path.join(app, 'icon.png'))
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out = ['/* generated by docs/sketches/b17_shot.py --icon %s (the approved sketch b17-shot.png F): do not edit. ARGB4444. */' % sys.argv[2],
               'static const uint16_t sicon48[48 * 48] = {']
        out += ['\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',' for r in range(48)]
        out.append('};')
        open(os.path.join(app, 'sicon.h'), 'w').write('\n'.join(out) + '\n')
    else:
        main()
