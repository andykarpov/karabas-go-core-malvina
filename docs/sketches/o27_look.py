#!/usr/bin/env python3
"""О27 sketches for approval: the Dock (windows under it, hidden, at a side), the dark theme, the small font:
    python3 docs/sketches/o27_look.py  ->  docs/sketches/o27-dock.png, o27-dark.png, o27-size.png
The wallpaper is the system's (sdk/os/pics/Wallpaper.mvp), the icons the programs' own. The dark theme is made the way the
code would: every colour of the look has a dark pair (THEMES); a colour without a pair is an error here."""
import os
import sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '../../sdk/tools'))
import o26_autostart as A26  # noqa: E402
import mvp              # noqa: E402

OD = A26.OD
TK, FR, DS, DK, DO, CU = OD.TK, OD.FR, OD.DS, OD.DK, OD.DO, OD.CU
R, B, W, H = FR.REG, FR.BOLD, 800, 600
TXT, ACC, ACC_L, LINE, WHITE, PAGE = TK.TXT, TK.ACC, TK.ACC_L, TK.LINE, (255, 255, 255), TK.PAGE
DIM, OFF, SIDE = (110, 116, 126), OD.OFF, OD.SIDE
SEP, BAR, BARLN = (214, 218, 224), (236, 238, 242), (176, 182, 192)

# ------------------------------------------------------------------ the themes: (text, fill) pairs
TEXT = {(30, 34, 40): 'txt', (24, 28, 34): 'txt', (40, 40, 40): 'txt', (150, 154, 160): 'off', (110, 116, 126): 'dim', (60, 66, 74): 'mid',
        (70, 76, 86): 'mid', (90, 96, 106): 'mid', (232, 234, 238): 'bar_off_t', (255, 255, 255): None, (220, 226, 236): None, (240, 242, 246): None}
FILL = {(247, 247, 247): 'page', (255, 255, 255): 'field', (232, 235, 240): 'side', (236, 238, 242): 'bar', (176, 182, 192): 'barln',
        (250, 250, 251): 'menu', (120, 128, 140): 'menuln', (214, 218, 224): 'sep', (210, 214, 220): 'sep', (150, 158, 170): 'line',
        (150, 156, 166): 'tbar_off', (126, 132, 142): 'tbrd_off', (240, 241, 243): 'offbg', (200, 204, 210): 'offln', (190, 196, 206): 'line',
        (206, 218, 238): 'sel2', (150, 176, 220): 'halo', (250, 250, 220): 'tip', (30, 34, 40): 'txt', (176, 184, 196): 'offln',
        (60, 90, 140): None, (84, 116, 170): None, (44, 68, 108): None, (36, 56, 92): None, (170, 196, 236): 'seltx', (220, 60, 50): None}
GRAD = {((255, 255, 255), (228, 231, 236)): 'bt', ((240, 241, 243), (236, 237, 239)): 'btoff', ((200, 206, 216), (176, 184, 196)): 'thumb',
        ((250, 251, 252), (236, 238, 242)): 'head', ((240, 242, 245), (224, 228, 234)): 'head'}
THEMES = {
    'graphite': dict(txt=(228, 230, 234), off=(112, 117, 126), dim=(160, 165, 174), mid=(194, 198, 206), bar_off_t=(168, 173, 182),
                     page=(41, 44, 49), field=(24, 28, 33), side=(33, 36, 41), bar=(24, 28, 33), barln=(12, 13, 15), menu=(49, 52, 57),
                     menuln=(92, 97, 106), sep=(68, 72, 79), line=(94, 99, 109), tbar_off=(66, 70, 78), tbrd_off=(24, 26, 29),
                     offbg=(46, 49, 54), offln=(74, 78, 86), sel2=(60, 74, 98), halo=(58, 84, 128), tip=(66, 66, 52), seltx=(62, 92, 142),
                     bt=((74, 78, 86), (58, 62, 69)), btoff=((50, 53, 58), (47, 50, 55)), thumb=((100, 106, 116), (82, 87, 96)),
                     head=((54, 57, 64), (46, 49, 55))),
    'night': dict(txt=(224, 231, 242), off=(116, 131, 155), dim=(148, 163, 186), mid=(184, 196, 214), bar_off_t=(156, 170, 192),
                  page=(33, 40, 57), field=(16, 24, 41), side=(24, 32, 49), bar=(16, 24, 41), barln=(8, 12, 16), menu=(41, 48, 66),
                  menuln=(78, 94, 120), sep=(54, 67, 88), line=(80, 96, 122), tbar_off=(50, 62, 82), tbrd_off=(14, 18, 26),
                  offbg=(33, 44, 57), offln=(58, 71, 92), sel2=(46, 68, 106), halo=(56, 84, 132), tip=(58, 62, 52), seltx=(58, 92, 150),
                  bt=((62, 76, 100), (46, 58, 78)), btoff=((40, 50, 67), (37, 47, 63)), thumb=((86, 102, 128), (68, 82, 106)),
                  head=((42, 53, 71), (35, 45, 61)))}
TH = None
_rect, _text, _gradv, _icon, _mark = FR.rect, FR.text, DK.gradv, FR.icon, TK.mark


def look(tab, c, what):
    if TH is None:
        return c
    c = tuple(c)
    if c not in tab:
        raise SystemExit('o27: no dark pair for the %s %s' % (what, c))
    return c if tab[c] is None else TH[tab[c]]


def gradv(b, x, y, w, h, c1, c2):
    k = (tuple(c1), tuple(c2))
    if TH is not None and k in GRAD:
        c1, c2 = TH[GRAD[k]]
    _gradv(b, x, y, w, h, c1, c2)


FR.rect = lambda b, x, y, w, h, c: _rect(b, x, y, w, h, look(FILL, c, 'fill'))
FR.text = lambda b, f, px, x, y, s, c: _text(b, f, px, x, y, s, look(TEXT, c, 'text'))
FR.icon = lambda k, c, size=16: _icon(k, look(TEXT, c, 'icon'), size)
TK.mark = lambda k, c, n=16: _mark(k, (110, 150, 220) if TH is not None and tuple(c) == ACC else c if tuple(c) in (ACC, WHITE, LINE) and k != 'disc' else look(FILL if k == 'disc' else TEXT, c, 'mark'), n)
DK.gradv = gradv


def put(b, im, x, y):
    """DS.put, cut at the screen's edges"""
    a = np.asarray(im).astype(np.int32)
    x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + a.shape[1]), min(H, y + a.shape[0])
    if x1 > x0 and y1 > y0:
        DS.put(b, Image.fromarray(a[y0 - y:y1 - y, x0 - x:x1 - x].astype(np.uint8), 'RGBA'), x0, y0)


def wallpaper():
    f = open(os.path.join(HERE, '../../sdk/os/pics/Wallpaper.mvp'), 'rb').read()
    p = mvp.unpack(f)
    p = p[0] if isinstance(p, tuple) else p
    p = np.asarray(p).astype(np.int32).reshape(H, W)
    r, g, b = p >> 11, p >> 5 & 63, p & 31
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], -1)


WALL = wallpaper()


# ------------------------------------------------------------------ the sizes: the normal look and the small one
class Size:
    def __init__(s, px, sm, row, bar, menu, base):
        s.px, s.sm, s.row, s.bar, s.menu, s.base = px, sm, row, bar, menu, base
        # px: the text, sm: the second one, row: a list's row, bar: the top bar and a title, menu: its row, base: y of the text in a row of `row`


BIG, SMALL = Size(13, 11, 20, 24, 24, 15), Size(11, 10, 16, 20, 19, 12)
S = BIG


def lab(b, x, y, s, c=TXT, f=R, px=None):
    return FR.text(b, f, px or S.px, x, y, s, c)


def topbar(b, prog, menus, x0=0):
    h = S.bar
    FR.rect(b, 0, 0, W, h, BAR)
    FR.rect(b, 0, h - 1, W, 1, BARLN)
    n = 20 if h == 24 else 16
    FR.put(b, DK.small(DK.icon('logo'), n), 6, 2)
    by = h - 7 if h == 24 else h - 6
    x = 32 + lab(b, 32, by, prog, (24, 28, 34), B) + 10
    for m in menus:
        lab(b, x + 8, by, m, (24, 28, 34))
        x += FR.width(R, S.px, m) + 16
    lab(b, W - 88, by, 'RU', (60, 66, 74), B)
    lab(b, W - 56, by, '18:01', (24, 28, 34))


def desk(sd=True):
    b = WALL.copy()
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    if sd:
        DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    return b


PIN = ['files', 'term', 'notepad', 'paint', 'calc', 'play', 'settings']


def dock(b, run=('files',), side='bottom', off=0, over=False):
    """the Dock; off: pixels of it beyond the edge (hidden 36); over: above a window, denser"""
    n, M, G, T = len(PIN) + 1, 8, 8, 32
    ln = M + 32 * n + G + M
    if side == 'bottom':
        x0, y0 = (W - ln) // 2, H - T - 4 + off
        w, h = ln, T
    else:
        x0, y0 = (4 - off) if side == 'left' else (W - T - 4 + off), 24 + (H - 24 - ln) // 2
        w, h = T, ln
    for j in range(max(0, y0), min(H, y0 + h)):
        a, z = (1, 1) if j in (y0, y0 + h - 1) else (0, 0)
        xa, xb = max(0, x0 + a), min(W, x0 + w - z)
        al = 226 if over else 146
        b[j, xa:xb] = (b[j, xa:xb] * (256 - al) + np.array(DS.DOCK) * al) >> 8
    if y0 < H:
        b[y0, max(0, x0 + 1):max(0, min(W, x0 + w - 1))] = DS.LINE
    for k in range(n):
        t = M + 32 * k + (G if k == n - 1 else 0)
        ix, iy = (x0 + t + 4, y0 + 3) if side == 'bottom' else (x0 + 4, y0 + t + 4)
        im = DS.to4444(DK.small(DK.icon('trash'), 24)) if k == n - 1 else A26.ic(PIN[k], 24)
        put(b, im, ix, iy)
        if k < n - 1 and PIN[k] in run:
            if side == 'bottom':
                b[y0 + 27:min(H, y0 + 29), ix + 10:ix + 14] = DS.DOT
            else:
                dx = x0 + 1 if side == 'left' else x0 + 29
                b[iy + 10:iy + 14, max(0, dx):max(0, min(W, dx + 2))] = DS.DOT
    t = M + 32 * (n - 1) + G // 2
    if side == 'bottom':
        b[y0 + 6:min(H, y0 + T - 6), x0 + t] = DS.LINE
    else:
        b[y0 + t, max(0, x0 + 6):max(0, min(W, x0 + T - 6))] = DS.LINE


def win(b, x, y, w, h, title, focus=True, buttons=('min', 'max', 'close')):
    """OD.win in the size S; cut at the screen's bottom"""
    t = S.bar
    FR.shadow(b, (x, y, w, h))
    FR.rect(b, x, y, w, h, DK.STB['border' if focus else 'border_off'])
    FR.rect(b, x + 1, y + 1, w - 2, t, DK.STB['bar' if focus else 'bar_off'])
    FR.rect(b, x + 1, y + 1 + t, w - 2, h - t - 2, PAGE)
    c = DK.STB['text' if focus else 'text_off']
    lab(b, x + 10, y + t - 6, title, c, B)
    for i, k in enumerate(buttons):
        FR.put(b, FR.icon(k, c), x + w - 1 - t * (len(buttons) - i) + (t - 16) // 2, y + 1 + (t - 16) // 2)
    return x + 1, y + 1 + t, w - 2, h - t - 2


FILES = [('dir', 'BASIC', ''), ('dir', 'Lua', ''), ('dir', 'Pictures', ''), ('dir', 'Sounds', ''), ('doc', 'demo.sh', '24 Б'), ('lua', 'hello.lua', '54 Б'),
         ('doc', 'notes.txt', '70 Б'), ('doc', 'readme.txt', '74 Б'), ('img', 'screen-01.png', '211 КБ'), ('img', 'screen-02.png', '198 КБ'),
         ('lua', 'snake.lua', '4,2 КБ'), ('doc', 'todo.txt', '1,1 КБ'), ('doc', 'заметки.txt', '3,4 КБ'), ('img', 'закат.bmp', '937 КБ'),
         ('doc', 'письмо.txt', '812 Б'), ('doc', 'план.md', '6,0 КБ'), ('doc', 'покупки.txt', '310 Б'), ('img', 'схема.png', '88 КБ'),
         ('doc', 'черновик.txt', '2,7 КБ'), ('doc', 'ядро.log', '41 КБ'), ('lua', 'часы.lua', '1,9 КБ'), ('doc', 'шпаргалка.txt', '5,5 КБ'),
         ('img', 'эскиз-1.png', '120 КБ'), ('img', 'эскиз-2.png', '131 КБ'), ('doc', 'яблоки.txt', '96 Б'), ('doc', 'ящик.txt', '1,0 КБ')]


def files(b, x, y, w, h, focus=True):
    cx, cy, cw, ch = win(b, x, y, w, h, 'Файлы — /disk/Documents', focus)
    k = S.row / 20
    sw = 140 if S is BIG else 126
    st = S.row + 2
    FR.rect(b, cx, cy, sw - 1, ch - st, SIDE)
    FR.rect(b, cx + sw - 1, cy, 1, ch - st, SEP)
    yy = cy + int(18 * k)
    lab(b, cx + 10, yy, 'ТОМА', DIM, B, S.sm)
    for i, (n, fr) in enumerate((('Диск', '2,7 МБ свободно'), ('SD2', '7,4 ГБ свободно'), ('RAM', '4,0 МБ свободно'))):
        ry = yy + int((26 + 40 * i) * k)
        put(b, OD.vol_icon(('disk', 'sd', 'ram')[i]), cx + 14, ry - int(4 * k))
        lab(b, cx + 36, ry, n, TXT, B)
        lab(b, cx + 36, ry + int(15 * k), fr, OFF, R, S.sm)
    yy += int(144 * k)
    lab(b, cx + 10, yy, 'МЕСТА', DIM, B, S.sm)
    for i, n in enumerate(('Документы', 'Программы', 'Корзина')):
        ry = yy + int((10 + 24 * i) * k)
        rh = S.row + 2
        if i == 0:
            FR.rect(b, cx + 4, ry, sw - 9, rh, ACC)
        put(b, OD.file_icon('dir') if i < 2 else OD.vol_icon('trash'), cx + 14, ry + (rh - 16) // 2)
        lab(b, cx + 36, ry + S.base + 1, n, WHITE if i == 0 else TXT)
    px, pw = cx + sw + 9, cw - sw - 19
    fh = S.row + 4
    for i, m in enumerate(('right', 'up')):
        TK.box(b, px + (fh + 6) * i, cy + 8, fh + 2, fh, WHITE, (228, 231, 236), True)
        TK.frame(b, px + (fh + 6) * i, cy + 8, fh + 2, fh, LINE)
        im = TK.mark(m, (60, 66, 74))
        FR.put(b, im.transpose(Image.FLIP_LEFT_RIGHT) if i == 0 else im, px + (fh + 6) * i + (fh + 2 - 16) // 2, cy + 8 + (fh - 16) // 2)
    fx = px + 2 * (fh + 6) + 4
    FR.rect(b, fx, cy + 8, px + pw - fx, fh, WHITE)
    TK.frame(b, fx, cy + 8, px + pw - fx, fh, LINE, cut=False)
    lab(b, fx + 6, cy + 8 + S.base + 2, '/disk/Documents')
    ty, th = cy + fh + 16, ch - fh - 16 - st - 10
    FR.rect(b, px, ty, pw, th, WHITE)
    hh = S.row + 2
    DK.gradv(b, px + 1, ty + 1, pw - 2, hh, (250, 251, 252), BAR)
    FR.rect(b, px, ty + hh, pw, 1, SEP)
    d0, d1 = px + pw - (122 if S is BIG else 104), px + pw - (198 if S is BIG else 168)
    lab(b, px + 8, ty + S.base + 1, 'Имя', (60, 66, 74), B)
    lab(b, d1 + 8, ty + S.base + 1, 'Размер', (60, 66, 74))
    lab(b, d0 + 8, ty + S.base + 1, 'Изменён', (60, 66, 74))
    for q in (d0, d1):
        FR.rect(b, q, ty + 4, 1, hh - 6, SEP)
    n = min((th - hh - 2) // S.row, len(FILES))
    for i in range(n):
        kd, nm, sz = FILES[i]
        ry = ty + hh + 1 + S.row * i
        on = i == 0
        if on:
            FR.rect(b, px + 1, ry, pw - 2, S.row, ACC if focus else (206, 218, 238))
        put(b, OD.file_icon({'doc': 'docs'}.get(kd, kd)), px + 6, ry + (S.row - 16) // 2)
        c = WHITE if on and focus else TXT
        lab(b, px + 27, ry + S.base, nm, c)
        lab(b, d0 - 8 - FR.width(R, S.px, sz), ry + S.base, sz, c if on else DIM)
        lab(b, d0 + 8, ry + S.base, '20.12.2026 14:46', c if on else DIM)
    TK.frame(b, px, ty, pw, th, LINE, cut=False)
    FR.rect(b, cx, cy + ch - st, cw, 1, SEP)
    lab(b, cx + 8, cy + ch - 6, '26 объектов, выделена папка · свободно 2,7 МБ из 16 МБ')
    return n


def note(b, x, y, w, h, focus=False, title='readme.txt — Блокнот'):
    cx, cy, cw, ch = win(b, x, y, w, h, title, focus)
    FR.rect(b, cx, cy, cw, ch, WHITE)
    for i, s in enumerate(('Malvina — своя машина и своя система.', '', 'Файлы, программы и настройки живут', 'на карте SD2, в папке /malvina.', '',
                           'Двойной щелчок по файлу откроет его', 'в подходящей программе.')):
        lab(b, cx + 8, cy + (18 * i + 18) * S.px // 13, s)


def arrow(b, x, y):
    CU.show(b, OD.ARROW, x, y)


FM = ('Файл', 'Правка', 'Вид', 'Справка')


# ------------------------------------------------------------------ the Dock
def d_now():
    b = desk()
    files(b, 0, 24, 800, 536)
    topbar(b, 'Файлы', FM)
    dock(b)
    return b


def d_over():
    b = desk()
    note(b, 40, 60, 420, 300)
    files(b, 150, 190, 600, 404)
    topbar(b, 'Файлы', FM)
    dock(b, ('files', 'notepad'), over=True)
    arrow(b, 420, 204)
    return b


def d_hidden(off):
    b = desk()
    files(b, 0, 24, 800, 576)
    topbar(b, 'Файлы', FM)
    if off < 36:
        dock(b, off=off, over=True)
        arrow(b, 330, 590)
    return b


def d_side(side, full):
    b = desk()
    if full:
        files(b, 40 if side == 'left' else 0, 24, 760, 576)
    else:
        note(b, 120, 70, 420, 300)
        files(b, 60, 200, 600, 340)
    topbar(b, 'Файлы', FM)
    dock(b, ('files',) if full else ('files', 'notepad'), side)
    return b


def sheet_dock():
    OD.sheet('О27: Dock (800×600, 1:1)',
             [('1: сейчас. Полоса под Dock во всю ширину закрыта для окон; развёрнутое окно 800×536', d_now()),
              ('2: «Всегда на виду»: окно заходит под Dock, а развёрнутое, как сейчас, встаёт над ним', d_over()),
              ('3: «Прятать». Dock ушёл за край, развёрнутое окно занимает всё: 800×576', d_hidden(36)),
              ('4: «Прятать», указатель упёрся в нижний край: Dock выехал поверх окна', d_hidden(0)),
              ('5: Dock слева, «всегда на виду», окно развёрнуто: 760×576', d_side('left', True)),
              ('6: Dock справа, значки томов отступают влево', d_right())],
             ['Место (снизу, слева, справа) и «прятать» — в «Настройках» и в меню правой кнопки на пустом месте Dock.',
              'Выезд: указатель дошёл до края и задержался на 0,2 с; уход: через 0,5 с после того, как указатель ушёл с Dock. Движение плавное, ~0,15 с.',
              'Во время игры или программы на весь экран (F11) Dock не выезжает.',
              'Над окном Dock плотнее, чем над столом: иначе сквозь него мешает текст окна.'],
             'o27-dock.png')


def d_right():
    b = WALL.copy()
    DK.desk_icon(b, 'disk', W - 84, 40, 'Диск')
    DK.desk_icon(b, 'sd', W - 84, 110, 'SD2')
    note(b, 60, 60, 420, 300)
    files(b, 100, 200, 600, 380)
    topbar(b, 'Файлы', FM)
    dock(b, ('files', 'notepad'), 'right')
    return b


# ------------------------------------------------------------------ the dark theme
MENU = [('Открыть', 'Enter', 'hover'), ('Открыть с помощью', '>', 'normal'), None, ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'normal'),
        ('Вставить', 'Ctrl+V', 'disabled'), None, ('Показывать скрытые', '', 'checked'), ('Удалить', 'Del', 'normal')]


def k_files():
    b = desk()
    note(b, 30, 44, 400, 260)
    files(b, 110, 120, 620, 420)
    topbar(b, 'Файлы', FM)
    dock(b, ('files', 'notepad'))
    OD.menu(b, 430, 260, MENU)
    arrow(b, 520, 278)
    return b


def k_ctl():
    b = desk()
    view_page(b, 40, 44, False)
    cx, cy, cw, ch = win(b, 330, 350, 420, 190, 'Блокнот', True, ('close',))
    FR.put(b, _mark('disc', (230, 160, 40), 16).resize((32, 32), Image.LANCZOS), cx + 16, cy + 18)
    _text(b, B, 18, cx + 29, cy + 41, '!', WHITE)
    lab(b, cx + 62, cy + 30, 'Сохранить изменения в «readme.txt»?', TXT, B)
    TK.label(b, cx + 62, cy + 52, 'Имя файла:')
    TK.field(b, cx + 62, cy + 62, 330, 'readme.txt', 'focus', sel=(0, 6))
    TK.check(b, cx + 62, cy + 98, 'Больше не спрашивать', True)
    TK.button(b, cx + cw - 14 - 110, cy + ch - 38, 110, 'Сохранить', 'normal', True, default=True)
    TK.button(b, cx + cw - 14 - 220, cy + ch - 38, 100, 'Отмена', 'normal', True)
    TK.button(b, cx + 14, cy + ch - 38, 130, 'Не сохранять', 'normal', True)
    topbar(b, 'Блокнот', FM)
    dock(b, ('settings', 'notepad'))
    return b


def view_page(b, x, y, focus=True, dark=None, small=False, hide=False, place='Снизу'):
    """«Настройки» → «Вид», a new page"""
    dark = TH is not None if dark is None else dark
    cx, cy, cw, ch = win(b, x, y, 660, 440, 'Настройки — Вид', focus, ('min', 'close'))
    rows = [('settings', 'Язык и клавиатура'), ('paint', 'Вид')] + A26.PAGES[1:]
    FR.rect(b, cx, cy, 169, ch, SIDE)
    FR.rect(b, cx + 169, cy, 1, ch, SEP)
    for k, (i, n) in enumerate(rows):
        yy = cy + 8 + 24 * k
        if k == 1:
            FR.rect(b, cx + 4, yy, 161, 22, ACC)
        put(b, A26.ic(i, 16), cx + 10, yy + 3)
        lab(b, cx + 32, yy + 16, n, WHITE if k == 1 else TXT)
    px = cx + 190
    lab(b, px, cy + 30, 'Вид', TXT, B)
    lab(b, px, cy + 66, 'Тема:')
    TK.radio(b, px + 110, cy + 53, 'Светлая', not dark)
    TK.radio(b, px + 220, cy + 53, 'Тёмная', dark)
    lab(b, px, cy + 102, 'Шрифт:')
    TK.radio(b, px + 110, cy + 89, 'Обычный', not small)
    TK.radio(b, px + 220, cy + 89, 'Мелкий', small)
    FR.rect(b, px, cy + 128, cw - 210, 1, SEP)
    lab(b, px, cy + 158, 'Dock:', TXT)
    OD.drop(b, px + 110, cy + 141, 150, place)
    TK.check(b, px + 110, cy + 180, 'Прятать за край экрана', hide)
    lab(b, px + 134, cy + 212, 'Выезжает, когда указатель упирается в этот край.', DIM)
    lab(b, px, cy + ch - 16, 'Изменения видны сразу, во всех окнах.', DIM)


def sheet_dark():
    global TH
    cells = []
    for nm, cap in (('graphite', 'A: графит'), ('night', 'B: ночная синева')):
        TH = THEMES[nm]
        cells += [(cap + ' — окна, список, меню', k_files()), (cap + ' — «Настройки» и диалог', k_ctl())]
    TH = None
    OD.sheet('О27: тёмная тема, два варианта (800×600, 1:1)', cells,
             ['Синий заголовок окна в фокусе и синее выделение остаются общими с обеими темами; Dock и обои не меняются.',
              'Не темнеют: доски и карты в играх, холст «Рисовалки», картинки. Терминал и так тёмный.',
              'Старые программы, которые о теме не знают, внутри окна остаются светлыми целиком, вместе с кнопками; рамка и меню у них тёмные.'],
             'o27-dark.png')


# ------------------------------------------------------------------ the small font
def z_files(s):
    global S
    S = s
    b = desk()
    n = files(b, 60, 50, 600, 440)
    topbar(b, 'Файлы', FM)
    dock(b)
    S = BIG
    return b, n


def z_page(left=False, **kw):
    b = desk()
    view_page(b, 60, 60, **kw)
    topbar(b, 'Настройки', ('Файл', 'Справка'))
    dock(b, ('settings',), 'left' if left else 'bottom')
    if left:
        arrow(b, 1, 330)
    return b


def sheet_size():
    b1, n1 = z_files(BIG)
    b2, n2 = z_files(SMALL)
    OD.sheet('О27: размер шрифта и страница «Вид» (800×600, 1:1)',
             [('1: «Обычный», как сейчас: 13 px, строка списка 20, в окне видно строк: %d' % n1, b1),
              ('2: «Мелкий»: 11 px (второстепенное 10), строка 16, заголовок окна и строка сверху 20; видно строк: %d' % n2, b2),
              ('3: «Настройки» → «Вид», новая страница', z_page()),
              ('4: та же страница: Dock слева, прячется; указатель у края, Dock выехал', z_page(True, hide=True, place='Слева'))],
             ['Плотнее становятся списки, таблицы, меню, заголовки окон и строка сверху: это рисует сама система, и во всех программах сразу.',
              'Окна с кнопками и полями («Настройки», диалоги, игры) сохраняют размер и расположение; текст в них становится мельче.',
              '11 и 10 px в наборе шрифтов уже есть, новый рисовать не нужно.'],
             'o27-size.png')


# ------------------------------------------------------------------ the code's colours: --c -> sdk/os/ui/dark.h
# the dark pair of every colour token of sdk/os/wm/{frame,desk,menu}.h and sdk/os/ui/look.h: a name of THEMES['night'], a colour, or
# None: the same in both. The states the sheet does not show (a button under the pointer, pressed, a selection without
# the keyboard) are steps of the same blue.
DARK = {
    'frame.h': dict(BAR=None, BAR_OFF='tbar_off', TEXT=None, TEXT_OFF='bar_off_t', BORDER=None, BORDER_OFF='tbrd_off', ICON=None, ICON_OFF='bar_off_t',
                    HOVER=None, CLOSE_HOVER=None),
    'desk.h': dict(TOP=None, BOT=None, BAR='bar', BAR_LINE='barln', BAR_TEXT='txt', BAR_LAYOUT='mid', LABEL=None, DOCK=None, DOCK_LINE=None, DOCK_DOT=None,
                   SW_BG=None, SW_LINE=None, SW_SEL=None, SW_TEXT=None, SW_DIM=None, SW_OFF=None),
    'menu.h': dict(BG='menu', LINE='menuln', SEP='sep', TEXT='txt', OFF='off', KEY_HOT=None, ACC=None, ACC_L=None, BACK='mid', TIP='tip', TIP_TEXT='txt'),
    'look.h': dict(PAGE='page', TEXT='txt', OFF='off', LINE='line', FIELD='field', ACC=None, ACC_L=None, HALO='halo', SEL='seltx', WHITE=None,
                   OFF_BG='offbg', OFF_LINE='offln', OFF_BOT=('btoff', 1), BT_TOP=('bt', 0), BT_BOT=('bt', 1), HV_TOP=(74, 92, 122), HV_BOT=(56, 72, 98),
                   PR_TOP=(34, 44, 60), PR_BOT=(42, 54, 72), PR_LINE=(96, 112, 140), DF_LINE=None, DF_HV_TOP=None, DF_HV_BOT=None, DF_PR_TOP=None,
                   DF_PR_BOT=None, CHECK_OFF='offln', TRACK='side', TRACK_EDGE='sep', THUMB_TOP=('thumb', 0), THUMB_BOT=('thumb', 1),
                   LIST_GREY=(50, 62, 84), TAB_TOP=('head', 0), TAB_BOT=('head', 1), TAB_LINE='line', TAB_TEXT='mid', ALERT=None, ARROW='mid',
                   GRID_SEL='sel2', HEAD_TOP=('head', 0), HEAD_TEXT='mid', CELL='dim', SIDE='side', SIDE_HEAD='dim', SIDE_SUB_SEL=None, TIP='tip',
                   TIP_TEXT='txt', TIP_LINE='menuln', GROOVE='offln', KNOB_LINE='menuln')}
PRE = {'frame.h': 'DECO_', 'desk.h': 'DESK_', 'menu.h': 'MENU_', 'look.h': 'UI_'}


def header():
    import re
    night, out = THEMES['night'], []
    for f, tab in DARK.items():
        src = open(os.path.join(HERE, '../../sdk/os', 'ui' if f == 'look.h' else 'wm', f), encoding='utf-8').read()
        have = {m[0]: int(m[1], 16) for m in re.findall(r'#define %s([A-Z_]+) 0xFF([0-9A-F]{6})u' % PRE[f], src)}
        if set(have) != set(tab):
            raise SystemExit('o27: %s: without a dark pair: %s; gone: %s' % (f, sorted(set(have) - set(tab)), sorted(set(tab) - set(have))))
        for k, v in tab.items():
            c = None if v is None else night[v] if isinstance(v, str) else night[v[0]][v[1]] if isinstance(v[0], str) else v
            out.append('#define %s%s_D 0xFF%06Xu' % (PRE[f], k, have[k] if c is None else c[0] << 16 | c[1] << 8 | c[2]))
    for n, l, d in (('UI_MARK', ACC, (110, 150, 220)), ('DESK_UPD', (40, 110, 200), (110, 150, 220))):
        out += ['#define %s 0xFF%02X%02X%02Xu' % ((n,) + l), '#define %s_D 0xFF%02X%02X%02Xu' % ((n,) + d)]
    im = np.asarray(DK.small(DK.icon('logo'), 16).convert('RGBA')).astype(int)
    px = [(a + 8) // 17 << 12 | (r + 8) // 17 << 8 | (g + 8) // 17 << 4 | (b + 8) // 17 for r, g, b, a in im.reshape(-1, 4)]
    px = [v if v >> 12 else 0 for v in px]
    rows = ['\t' + ', '.join('0x%04X' % v for v in px[16 * y:16 * y + 16]) + ',' for y in range(16)]
    return '\n'.join(['/* generated by docs/sketches/o27_look.py --c (the approved sketch o27-dark.png B): do not edit.',
                      ' * X_D: the dark theme\'s colour for the token X of wm/frame.h, desk.h, menu.h and ui/look.h; UI_MARK: the accent of a radio\'s ring and',
                      ' * dot, DESK_UPD: the updates\' arrow (both themes here); the sign for the small top bar, 16 x 16 ARGB4444. */'] + out +
                     ['static const uint16_t desk_logo16[16 * 16] = {'] + rows + ['};', ''])


if __name__ == '__main__':
    if sys.argv[1:] == ['--c']:
        open(os.path.join(HERE, '../../sdk/os/ui/dark.h'), 'w', encoding='utf-8').write(header())
        sys.exit(0)
    {'dock': sheet_dock, 'dark': sheet_dark, 'size': sheet_size}[sys.argv[1]]() if len(sys.argv) > 1 else [f() for f in (sheet_dock, sheet_dark, sheet_size)]
