#!/usr/bin/env python3
"""О6.0 sketches for approval: the desktop's programs. Three sheets, each 800x600 screens at 1:1 in the
approved look (desktop B: the top bar; the Dock 32 px with 24-pixel icons; frame B; toolkit finish B;
menus on one layer, a submenu in place of its menu):
    o6-launch.png    how programs start: the logo's menu (A), a window of programs (B), one long menu (C)
    o6-files.png     the file manager: a list with columns (A), icons (B), two panels (C); copying, an empty folder
    o6-settings.png  settings: tabs (A), sections on the left (B), a panel of icons (C); the time zone list

    python3 docs/sketches/o6_desk.py  ->  docs/sketches/o6-*.png
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR    # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock as DO     # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_cursor as CU   # noqa: E402

W, H = 800, 600
R, B = FR.REG, FR.BOLD
ACC, ACC_L, TXT, OFF, PAGE, LINE = TK.ACC, TK.ACC_L, TK.TXT, TK.TXT_OFF, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
SIDE = (232, 235, 240)
ROOT = os.path.join(HERE, '..', '..')
ARROW = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))


# ------------------------------------------------------------------ icons
def gear(n):
    import math
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = n * S / 2
    ol = (20, 24, 30, 255)
    pts = []
    for k in range(48):
        a = math.radians(k * 7.5)
        r = (0.46 if (k // 3) % 2 == 0 else 0.36) * n * S
        pts.append((c + r * math.cos(a), c + r * math.sin(a)))
    d.polygon(pts, fill=(150, 158, 172, 255), outline=ol)
    d.line(pts + [pts[0]], fill=ol, width=int(0.04 * n * S))
    d.ellipse([c - 0.14 * n * S, c - 0.14 * n * S, c + 0.14 * n * S, c + 0.14 * n * S], fill=(236, 238, 242, 255), outline=ol, width=int(0.04 * n * S))
    return im.resize((n, n), Image.LANCZOS)


def lua(n):
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [x * S * n / 32 for x in v]
    d.ellipse(P(3, 3, 29, 29), fill=(0, 0, 128, 255))
    d.ellipse(P(16, 6, 23, 13), fill=(255, 255, 255, 255))
    d.ellipse(P(24, 1, 31, 8), fill=(0, 0, 128, 255))
    f = ImageFont.truetype(B, int(10 * S * n / 32))
    d.text(P(8, 15), 'Lua', font=f, fill=(255, 255, 255, 255))
    return im.resize((n, n), Image.LANCZOS)


def png(name, n):
    return Image.open(os.path.join(ROOT, 'sdk', 'tests', 'o4tab', name + '.png')).convert('RGBA').resize((n, n), Image.LANCZOS)


def prog_icon(kind, n):
    if kind == 'settings':
        im = gear(n)
    elif kind == 'lua':
        im = lua(n)
    elif kind in ('paint', 'clock'):
        im = png(kind, n)
    else:
        im = DO.app(kind, n)
    return DS.to4444(im)


def file_icon(kind, n=16):
    """the file manager's small icons"""
    if kind == 'dir':
        return DS.to4444(DO.app('files', n))
    if kind == 'prog':
        return DS.to4444(DK.small(DK.icon('win'), n))
    if kind == 'lua':
        return DS.to4444(lua(n))
    if kind == 'img':
        return DS.to4444(png('paint', n))
    return DS.to4444(DO.app('docs', n))


def vol_icon(kind, n=16):
    return DS.to4444(DK.small(DK.icon(kind), n))


# ------------------------------------------------------------------ the desktop
PROGS = [('files', 'Файлы'), ('term', 'Терминал'), ('settings', 'Настройки'), ('lua', 'Lua'), ('clock', 'Часы'),
         ('paint', 'Рисовалка'), ('calc', 'Калькулятор'), ('docs', 'Документы')]


def topbar(b, prog, menus, logo_open=False, open_menu=None):
    BH = 24
    TK.rect(b, 0, 0, W, BH, (236, 238, 242))
    TK.rect(b, 0, BH - 1, W, 1, (176, 182, 192))
    if logo_open:
        TK.rect(b, 0, 0, 32, BH - 1, ACC)
    FR.put(b, DK.small(DK.icon('logo'), 20), 6, 2)
    x = 32 + TK.label(b, 32, 17, prog, (24, 28, 34), B) + 10
    mx = 0
    for m in menus:
        mw = FR.width(R, 13, m) + 16
        if m == open_menu:
            TK.rect(b, x, 0, mw, BH - 1, ACC)
            mx = x
        TK.label(b, x + 8, 17, m, WHITE if m == open_menu else (24, 28, 34))
        x += mw
    TK.label(b, W - 88, 17, 'RU', (60, 66, 74), B)
    TK.label(b, W - 56, 17, '18:01', (24, 28, 34))
    return mx


def dock(b, pinned, running, extra=0, fixed=True):
    """the Dock (o4-dock-small A): pinned programs (a dot: running), running ones not pinned, the line,
    minimised windows (extra), the trash. fixed: margins 8 and the line in the middle of an 8 gap (О6, the
    user on the board: icons oddly centred); else as wm draws it now (margins 12, the line 1 px after the
    last program, the trash 6 further)"""
    dh, n, pitch, top = 32, 24, 32, 3
    M, G, L = (8, 8, 4) if fixed else (12, 6, 1)      # margin, the gap with the line, the line's place in it
    icons = [(k, k in running) for k in pinned] + [(k, True) for k in running if k not in pinned]
    w = M + pitch * (len(icons) + extra + 1) + G + M
    x0, y = (W - w) // 2, H - dh - 4
    DS.mix(b, x0 + 1, y + 1, w - 2, dh - 2, DS.DOCK)
    DS.mix(b, x0, y + 1, 1, dh - 2, DS.DOCK)
    DS.mix(b, x0 + w - 1, y + 1, 1, dh - 2, DS.DOCK)
    DS.mix(b, x0 + 1, y + dh - 1, w - 2, 1, DS.DOCK)
    b[y, x0 + 1:x0 + w - 1] = DS.LINE
    x, off = x0 + M, (pitch - n) // 2
    pos = {}
    for k, run in icons:
        DS.put(b, prog_icon(k, n), x + off, y + top)
        if run:
            b[y + dh - 5:y + dh - 3, x + pitch // 2 - 2:x + pitch // 2 + 2] = DS.DOT
        pos[k] = x + pitch // 2
        x += pitch
    b[y + 6:y + dh - 6, x + L] = DS.LINE
    x += G
    for _ in range(extra):
        DS.put(b, DS.to4444(DK.small(DK.icon('win'), n)), x + off, y + top)
        x += pitch
    DS.put(b, DS.to4444(DK.small(DK.icon('trash'), n)), x + off, y + top)
    return pos, y


def desk(prog='Файлы', menus=('Файл', 'Правка', 'Вид', 'Справка'), sd2=False, **kw):
    b = np.zeros((H, W, 3), np.int32)
    DK.gradv(b, 0, 24, W, H - 24, DK.TOP, DK.BOT)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    if sd2:
        DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    return b


def win(b, x, y, w, h, title, focus=True, buttons=('min', 'max', 'close')):
    FR.shadow(b, (x, y, w, h))
    FR.window(b, DK.STB, x, y, w, h, title, focus, buttons=buttons)
    TK.rect(b, x + 1, y + 25, w - 2, h - 26, PAGE)
    return x + 1, y + 25, w - 2, h - 26


def clip(s, font, px, w):
    if FR.width(font, px, s) <= w:
        return s
    while s and FR.width(font, px, s + '…') > w:
        s = s[:-1]
    return s.rstrip() + '…'


def menu(b, x, y, items, w=230, top_arrow=False, bottom_arrow=False):
    """a menu (approved: one layer, the item under the mouse blue, finish B); an item: (text, key, state, icon)
    key '>' a submenu, '<' the header of a submenu in place; top/bottom arrows: a long menu scrolled"""
    h = sum(8 if it is None else 24 for it in items) + 8 + (16 if top_arrow else 0) + (16 if bottom_arrow else 0)
    FR.shadow(b, (x, y, w, h))
    TK.rect(b, x, y, w, h, (250, 250, 251))
    TK.frame(b, x, y, w, h, (120, 128, 140), cut=False)
    yy = y + 4
    if top_arrow:
        FR.put(b, TK.mark('up', (90, 96, 106)), x + w // 2 - 8, yy)
        yy += 16
    for it in items:
        if it is None:
            TK.rect(b, x + 8, yy + 4, w - 16, 1, (214, 218, 224))
            yy += 8
            continue
        text, key, state, ic = (it + (None,))[:4]
        if state == 'hover':
            DK.gradv(b, x + 3, yy, w - 6, 24, ACC_L, ACC)
        tc = WHITE if state == 'hover' else OFF if state == 'disabled' else TXT
        tx = x + 28
        if state == 'checked':
            FR.put(b, TK.mark('check', TXT), x + 6, yy + 4)
        if ic is not None:
            DS.put(b, ic, x + 8, yy + 4)
            tx = x + 32
        if key == '<':
            FR.put(b, TK.mark('right', tc).transpose(Image.FLIP_LEFT_RIGHT), x + 8, yy + 4)
            TK.label(b, tx, yy + 17, text, tc, B)
        else:
            TK.label(b, tx, yy + 17, text, tc)
        if key == '>':
            FR.put(b, TK.mark('right', tc), x + w - 22, yy + 4)
        elif key and key != '<':
            kw = FR.width(R, 13, key)
            TK.label(b, x + w - 12 - kw, yy + 17, key, (220, 226, 236) if state == 'hover' else OFF)
        yy += 24
    if bottom_arrow:
        FR.put(b, TK.mark('down', (90, 96, 106)), x + w // 2 - 8, yy)
    return h


def tip(b, x, y, s):
    DO.tip(b, x, y, s)


def drop(b, x, y, w, text, state='normal'):
    """MV_UI_DROP: a box like a button with the value and a down mark"""
    TK.box(b, x, y, w, 24, (255, 255, 255), (228, 231, 236), True)
    TK.frame(b, x, y, w, 24, ACC if state == 'focus' else LINE)
    TK.label(b, x + 8, y + 17, clip(text, R, 13, w - 34), TXT)
    FR.put(b, TK.mark('down', (60, 66, 74)), x + w - 22, y + 4)


def spin(b, x, y, w, text):
    """a number field with up / down (NEW: not in ui)"""
    TK.field(b, x, y, w, text, 'normal')
    TK.rect(b, x + w - 16, y + 1, 15, 22, (236, 238, 242))
    TK.rect(b, x + w - 16, y + 1, 1, 22, (210, 214, 220))
    FR.put(b, TK.mark('up', (60, 66, 74)).resize((12, 12), Image.LANCZOS), x + w - 14, y + 1)
    FR.put(b, TK.mark('down', (60, 66, 74)).resize((12, 12), Image.LANCZOS), x + w - 14, y + 11)


def progress(b, x, y, w, part):
    """a progress bar (NEW)"""
    TK.rect(b, x, y, w, 14, (255, 255, 255))
    TK.frame(b, x, y, w, 14, LINE, cut=False)
    DK.gradv(b, x + 2, y + 2, int((w - 4) * part), 10, ACC_L, ACC)


def new_mark(b, x, y, s='НОВОЕ'):
    """a red note on the sketch (not part of the screen): an element ui does not have yet"""
    tw = FR.width(B, 10, s)
    TK.rect(b, x, y, tw + 8, 14, (200, 40, 40))
    FR.text(b, B, 10, x + 4, y + 11, s, WHITE)


# ------------------------------------------------------------------ sheets
def sheet(title, cells, notes, name, strip=None):
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    rows = (len(cells) + 1) // 2
    sh = strip.shape[0] + 30 if strip is not None else 0
    CW = 2 * W + 30
    canvas = Image.new('RGB', (CW, 40 + rows * (H + 34) + sh + 24 * len(notes) + 20), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), title, font=bold, fill=(0, 0, 0))
    for k, (cap, s) in enumerate(cells):
        x, y = 10 + (k % 2) * (W + 10), 40 + (k // 2) * (H + 34)
        d.text((x, y), cap, font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(s.clip(0, 255).astype(np.uint8)), (x, y + 22))
    y = 40 + rows * (H + 34)
    if strip is not None:
        canvas.paste(Image.fromarray(strip.clip(0, 255).astype(np.uint8)), (10, y + 4))
        y += sh
    for i, t in enumerate(notes):
        d.text((10, y + 4 + i * 24), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, name))


# ---- launch
LOGO_MENU = [('О Malvina', '', 'normal'), None, ('Программы', '>', 'hover'), ('Недавние', '>', 'normal'), None,
             ('Файлы', '', 'normal'), ('Настройки…', '', 'normal'), None, ('Перезапуск…', '', 'normal')]


def launch_a(sub=False):
    b = desk()
    pos, dy = dock(b, ['files', 'term', 'settings'], ['term', 'clock'])
    cx, cy, cw, ch = win(b, 60, 90, 420, 260, 'Часы', False)
    FR.put(b, png('clock', 48).resize((120, 120), Image.LANCZOS), cx + 150, cy + 50)
    topbar(b, 'Терминал', ('Файл', 'Правка', 'Вид', 'Справка'), logo_open=True)
    if not sub:
        h = menu(b, 0, 23, LOGO_MENU)
        CU.show(b, ARROW, 150, 23 + 4 + 24 + 8 + 12)
    else:
        items = [('Программы', '<', 'normal'), None] + \
                [(n, '', 'hover' if k == 1 else 'normal', prog_icon(kd, 16)) for k, (kd, n) in enumerate(PROGS)]
        h = menu(b, 0, 23, items)
        CU.show(b, ARROW, 140, 23 + 4 + 32 + 24 + 10)
    tip(b, pos['settings'], dy - 26, 'Настройки')
    return b


def launch_b():
    b = desk()
    pos, dy = dock(b, ['files', 'term', 'settings'], ['term'])
    cx, cy, cw, ch = win(b, 150, 70, 456, 330, 'Программы', True, buttons=('close',))
    for k, (kd, n) in enumerate(PROGS):
        x, y = cx + 16 + (k % 4) * 106, cy + 16 + (k // 4) * 96
        if k == 1:
            TK.rect(b, x + 2, y, 102, 88, (206, 218, 238))
            TK.frame(b, x + 2, y, 102, 88, ACC_L)
        DS.put(b, prog_icon(kd, 48), x + 29, y + 10)
        tw = FR.width(R, 13, n)
        TK.label(b, x + 53 - tw // 2, y + 76, n, TXT)
    TK.rect(b, cx, cy + ch - 44, cw, 1, (214, 218, 224))
    TK.label(b, cx + 16, cy + ch - 17, 'Двойной щелчок или Enter — запуск', OFF)
    new_mark(b, cx + cw - 120, cy + 4, 'НОВОЕ: сетка')
    topbar(b, 'Программы', ('Файл', 'Вид'))
    CU.show(b, ARROW, cx + 16 + 106 + 70, cy + 16 + 60)
    return b


def launch_c():
    b = desk()
    pos, dy = dock(b, ['files', 'term', 'settings'], ['term'])
    topbar(b, 'Терминал', ('Файл', 'Правка', 'Вид', 'Справка'), logo_open=True)
    more = PROGS + [('docs', 'Просмотр картинок'), ('calc', 'Проигрыватель'), ('docs', 'Редактор'),
                    ('term', 'Монитор памяти'), ('calc', 'Ещё одна программа')]
    items = [(n, '', 'hover' if k == 4 else 'normal', prog_icon(kd, 16)) for k, (kd, n) in enumerate(more[:11])]
    items += [None, ('Настройки…', '', 'normal'), ('О Malvina', '', 'normal'), ('Перезапуск…', '', 'normal')]
    menu(b, 0, 23, items, bottom_arrow=True)
    CU.show(b, ARROW, 120, 23 + 4 + 24 * 4 + 12)
    new_mark(b, 236, 23 + 4 + 24 * 11 + 6, 'НОВОЕ: прокрутка')
    return b


def launch_strip():
    s = np.full((210, 2 * W + 10, 3), 255, np.int32)
    FR.text(s, B, 13, 0, 16, 'Значки программ: 48 × 48 из MVX2, в Dock — пополам (24 × 24, правка 54)', TXT)
    x = 0
    for kd, n in PROGS[:4]:
        DS.put(s, prog_icon(kd, 48), x + 10, 30)
        DS.put(s, prog_icon(kd, 24), x + 70, 42)
        FR.text(s, R, 13, x + 10, 100, n, TXT)
        x += 120
    FR.text(s, R, 12, 0, 124, 'Файлы, Настройки, Lua — новые; Часы, Рисовалка — из тестов О4', OFF)
    # the Dock's context menu, 1:1, over the desktop gradient
    bx = 520
    bg = np.zeros((200, 360, 3), np.int32)
    DK.gradv(bg, 0, 0, 360, 200, DK.TOP, DK.BOT)
    s[6:206, bx:bx + 360] = bg
    FR.text(s, B, 13, bx + 370, 16, 'Правая кнопка на значке в Dock:', TXT)
    FR.text(s, R, 13, bx + 370, 36, 'закрепить / убрать, закрыть окна программы.', TXT)
    FR.text(s, R, 13, bx + 370, 56, 'Перетаскивание значков — позже.', OFF)
    sub = s[6:206, bx:bx + 360]
    menu(sub, 40, 20, [('Открыть новое окно', '', 'normal'), None, ('Закреплён в Dock', '', 'checked'),
                       ('Закрыть все окна', '', 'hover')], w=210)
    return s


def dock_fix_strip():
    """the Dock now (wm) and fixed, 3 x, as on the board's o5demo: the terminal and the trash"""
    s = np.full((150, 2 * W + 10, 3), 255, np.int32)
    for k, (fixed, cap) in enumerate(((False, 'Dock сейчас (wm): поля 18 / 22, черта в 9 от значка и в 16 от корзины'),
                                      (True, 'поправлено: поля по 8, черта посередине промежутка 8 — ячейки по 32 симметричны'))):
        b = np.zeros((H, W, 3), np.int32)
        DK.gradv(b, 0, 24, W, H - 24, DK.TOP, DK.BOT)
        dock(b, ['term'], ['term'], fixed=fixed)
        z = np.repeat(np.repeat(b[H - 40:H, 340:460], 3, 0), 3, 1)
        x = k * (W + 10)
        FR.text(s, R, 13, x, 16, cap, TXT)
        s[26:26 + z.shape[0], x:x + z.shape[1]] = z
    return s


# ---- files
FILES = [('dir', 'System', '', '05.12.2026 23:48'), ('dir', 'Fonts', '', '05.12.2026 23:48'), ('dir', 'Программы', '', '06.12.2026 12:10'),
         ('dir', 'Документы', '', '06.12.2026 17:55'), ('prog', 'term.mvx', '81 КБ', '06.12.2026 18:01'), ('prog', 'lua.mvx', '163 КБ', '06.12.2026 18:01'),
         ('txt', 'отчёт за декабрь 2026 года, окончательный вариант.txt', '12 КБ', '06.12.2026 17:40'), ('lua', 'заметки.lua', '2 КБ', '05.12.2026 22:10'),
         ('lua', 'hello.lua', '312 Б', '06.12.2026 18:01'), ('txt', 'demo.sh', '128 Б', '06.12.2026 18:01'), ('prog', 'AUTORUN.MVX', '207 КБ', '06.12.2026 18:01'),
         ('img', 'картинка.png', '96 КБ', '01.12.2026 09:30'), ('txt', 'readme.txt', '4 КБ', '01.12.2026 09:31'), ('txt', 'список дел.txt', '1 КБ', '02.12.2026 20:00'),
         ('img', 'обои.png', '480 КБ', '03.12.2026 11:12'), ('txt', 'последний.txt', '0 Б', '04.12.2026 08:00'),
         ('txt', 'план О6.txt', '3 КБ', '06.12.2026 19:20'), ('lua', 'игра.lua', '9 КБ', '04.12.2026 21:00'), ('txt', 'z.txt', '1 Б', '04.12.2026 21:05')]


def toolbar(b, x, y, w, path):
    for k, mk in enumerate(('left', 'up')):
        TK.box(b, x + k * 30, y, 26, 24, (255, 255, 255), (228, 231, 236), True)
        TK.frame(b, x + k * 30, y, 26, 24, LINE)
        m = TK.mark('right', (60, 66, 74))
        m = m.transpose(Image.FLIP_LEFT_RIGHT) if mk == 'left' else TK.mark('up', (60, 66, 74))
        FR.put(b, m, x + k * 30 + 5, y + 4)
    TK.field(b, x + 64, y, w - 64, path, 'normal')


def sidebar(b, x, y, h, sel=0, sd2=False):
    TK.rect(b, x, y, 140, h, SIDE)
    TK.rect(b, x + 139, y, 1, h, (210, 214, 220))
    FR.text(b, B, 11, x + 10, y + 18, 'ТОМА', (110, 116, 126))
    for k, (kind, n, sub) in enumerate((('disk', 'Диск', '9,8 МБ свободно'), ('sd', 'SD2', 'нет карты' if not sd2 else '1,9 ГБ свободно'),
                                         ('ram', 'RAM', '1,1 МБ свободно'))):
        yy = y + 28 + k * 40
        off = kind == 'sd' and not sd2
        if k == sel:
            TK.rect(b, x + 4, yy, 131, 38, ACC)
        DS.put(b, vol_icon(kind, 24), x + 10, yy + 7)
        tc = WHITE if k == sel else OFF if off else TXT
        TK.label(b, x + 42, yy + 16, n, tc, B)
        FR.text(b, R, 11, x + 42, yy + 31, sub, (210, 220, 236) if k == sel else OFF)
    FR.text(b, B, 11, x + 10, y + 162, 'МЕСТА', (110, 116, 126))
    for k, n in enumerate(('Документы', 'Программы', 'Корзина')):
        yy = y + 172 + k * 24
        DS.put(b, vol_icon('trash', 16) if n == 'Корзина' else file_icon('dir'), x + 12, yy + 4)
        TK.label(b, x + 36, yy + 17, n, TXT)


def dots(b, x, y, w, h, c):
    """a dotted frame (the cursor row of a multi-selection)"""
    for i in range(0, w, 2):
        TK.rect(b, x + i, y, 1, 1, c)
        TK.rect(b, x + i, y + h - 1, 1, 1, c)
    for i in range(0, h, 2):
        TK.rect(b, x, y + i, 1, 1, c)
        TK.rect(b, x + w - 1, y + i, 1, 1, c)


def table(b, x, y, w, h, rows, sel=4, empty=False, cursor=None, focus=True):
    """a list with columns and a header (NEW: MV_UI_LIST has one column, no header); sel: a row or a set of rows
    (multi-selection), cursor: the dotted row, focus False: the selection grey"""
    TK.rect(b, x, y, w, h, WHITE)
    cols = [('Имя', w - 15 - 80 - 130), ('Размер', 80), ('Изменён', 130)]
    DK.gradv(b, x, y, w - 15, 22, (250, 251, 252), (228, 231, 236))
    TK.rect(b, x, y + 22, w, 1, LINE)
    cx = x
    for k, (n, cw) in enumerate(cols):
        TK.label(b, cx + 8, y + 16, n, (60, 66, 74), B if k == 0 else R)
        if k == 0:
            FR.put(b, TK.mark('up', (60, 66, 74)).resize((12, 12), Image.LANCZOS), cx + 14 + FR.width(B, 13, n), y + 6)
        if k:
            TK.rect(b, cx, y + 3, 1, 16, (200, 204, 210))
        cx += cw
    if empty:
        s = 'Папка пуста'
        TK.label(b, x + (w - FR.width(R, 13, s)) // 2, y + 80, s, OFF)
    yy = y + 23
    for k, (kind, n, size, date) in enumerate(rows):
        if yy + 20 > y + h:
            break
        on = k in sel if isinstance(sel, (set, frozenset)) else k == sel
        if on:
            TK.rect(b, x, yy, w - 15, 20, ACC if focus else (212, 218, 228))
        if k == cursor:
            dots(b, x + 1, yy + 1, w - 17, 18, WHITE if on and focus else ACC)
        tc = WHITE if on and focus else TXT
        DS.put(b, file_icon(kind), x + 6, yy + 2)
        TK.label(b, x + 28, yy + 15, clip(n, R, 13, cols[0][1] - 34), tc, R)
        sw = FR.width(R, 13, size)
        TK.label(b, x + cols[0][1] + cols[1][1] - 8 - sw, yy + 15, size, tc if on and focus else (90, 96, 106))
        TK.label(b, x + cols[0][1] + cols[1][1] + 8, yy + 15, date, tc if on and focus else (90, 96, 106))
        yy += 20
    vis = (h - 23) // 20
    if not empty and len(rows) > vis:
        TK.scrollbar(b, x + w - 15, y + 23, h - 23, 2, (h - 27) * vis // len(rows), True)
    TK.frame(b, x, y, w, h, LINE, cut=False)


def status(b, x, y, w, s):
    TK.rect(b, x, y, w, 1, (214, 218, 224))
    FR.text(b, R, 12, x + 8, y + 16, s, (90, 96, 106))


FM_MENUS = ('Файл', 'Правка', 'Вид', 'Перейти', 'Справка')


def files_a(empty=False):
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = win(b, 24, 40, 700, 476, 'Файлы — /disk/Документы' if empty else 'Файлы — /disk')
    sidebar(b, cx, cy, ch - 22, sd2=False)
    toolbar(b, cx + 150, cy + 8, cw - 160, '/disk/Документы' if empty else '/disk')
    table(b, cx + 150, cy + 40, cw - 160, ch - 72, [] if empty else FILES, empty=empty)
    status(b, cx, cy + ch - 22, cw, 'пусто' if empty else '19 объектов, выделен 1 (81 КБ) · свободно 9,8 МБ из 16 МБ')
    new_mark(b, cx + 150, cy + ch - 46, 'НОВОЕ: столбцы')
    new_mark(b, cx + 6, cy + ch - 40, 'НОВОЕ: боковая')
    topbar(b, 'Файлы', FM_MENUS)
    return b, (cx, cy, cw, ch)


def files_b():
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = win(b, 24, 40, 700, 476, 'Файлы — /disk')
    sidebar(b, cx, cy, ch - 22)
    toolbar(b, cx + 150, cy + 8, cw - 160, '/disk')
    gx, gy, gw, gh = cx + 150, cy + 40, cw - 160, ch - 72
    TK.rect(b, gx, gy, gw, gh, WHITE)
    TK.frame(b, gx, gy, gw, gh, LINE, cut=False)
    cols = (gw - 15) // 88
    for k, (kind, n, size, date) in enumerate(FILES):
        x, y = gx + 6 + (k % cols) * 88, gy + 6 + (k // cols) * 76
        if y + 72 > gy + gh:
            break
        if k == 6:
            TK.rect(b, x + 2, y, 84, 72, (206, 218, 238))
            TK.frame(b, x + 2, y, 84, 72, ACC_L)
        ic = file_icon(kind, 32) if kind != 'dir' else DS.to4444(DO.app('files', 32))
        DS.put(b, ic, x + 28, y + 6)
        nm = clip(n, R, 12, 80)
        tw = FR.width(R, 12, nm)
        FR.text(b, R, 12, x + 44 - tw // 2, y + 56, nm, TXT)
    TK.scrollbar(b, gx + gw - 15, gy + 1, gh - 2, 2, 260, True)
    status(b, cx, cy + ch - 22, cw, '19 объектов, выделен 1 · свободно 9,8 МБ из 16 МБ')
    tip(b, gx + 6 + (6 % cols) * 88 + 44 + 60, gy + 6 + (6 // cols) * 76 + 74, 'отчёт за декабрь 2026 года, окончательный вариант.txt')
    new_mark(b, gx + gw - 120, gy + 4, 'НОВОЕ: значки')
    topbar(b, 'Файлы', FM_MENUS)
    return b


def panel(b, x, y, w, h, path, rows, active, sel):
    TK.rect(b, x, y, w, h, WHITE)
    TK.frame(b, x, y, w, h, ACC if active else LINE, cut=False)
    if active:
        DK.gradv(b, x + 1, y + 1, w - 2, 20, ACC_L, ACC)
    else:
        TK.rect(b, x + 1, y + 1, w - 2, 20, (226, 230, 236))
    TK.label(b, x + 8, y + 16, path, WHITE if active else TXT, B)
    yy = y + 22
    for k, (kind, n, size, date) in enumerate(rows):
        if yy + 20 > y + h - 22:
            break
        if k == sel:
            TK.rect(b, x + 1, yy, w - 2, 20, ACC if active else (210, 216, 226))
        tc = WHITE if k == sel and active else TXT
        DS.put(b, file_icon(kind), x + 6, yy + 2)
        TK.label(b, x + 28, yy + 15, clip(n, R, 13, w - 110), tc)
        sw = FR.width(R, 13, size or 'папка')
        TK.label(b, x + w - 10 - sw, yy + 15, size or 'папка', tc if k == sel and active else (90, 96, 106))
        yy += 20
    TK.rect(b, x + 1, y + h - 22, w - 2, 1, (214, 218, 224))
    FR.text(b, R, 12, x + 8, y + h - 7, '19 объектов · 9,8 МБ свободно' if path.startswith('/disk') else '3 объекта · 1,1 МБ свободно', (90, 96, 106))


def files_c():
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['files'])
    cx, cy, cw, ch = win(b, 10, 34, 780, 486, 'Файлы', True)
    hw = (cw - 24) // 2
    panel(b, cx + 8, cy + 8, hw, ch - 52, '/disk', FILES, True, 6)
    panel(b, cx + 16 + hw, cy + 8, hw, ch - 52, '/ram', [('dir', '..', '', ''), ('txt', 'list.txt', '2 КБ', ''), ('lua', 'tmp.lua', '1 КБ', '')], False, 1)
    keys = ('F3 Смотреть', 'F4 Правка', 'F5 Копия', 'F6 Перенос', 'F7 Папка', 'F8 Удалить')
    bw = (cw - 16 - 5 * 6) // 6
    for k, s in enumerate(keys):
        TK.button(b, cx + 8 + k * (bw + 6), cy + ch - 38, bw, s, 'normal', True)
    topbar(b, 'Файлы', FM_MENUS)
    return b


def files_d():
    """A in an empty folder, SD2 absent, and a copy running"""
    b, (cx, cy, cw, ch) = files_a(empty=True)
    ax, ay, aw, ah = 230, 230, 380, 150
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Копирование', True, buttons=())
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    TK.label(b, ax + 16, ay + 50, 'В /disk/Документы: 3 из 12 файлов')
    TK.label(b, ax + 16, ay + 70, clip('отчёт за декабрь 2026 года, окончательный вариант.txt', R, 13, aw - 32), (90, 96, 106))
    progress(b, ax + 16, ay + 82, aw - 32, 0.3)
    new_mark(b, ax + aw - 140, ay + 98, 'НОВОЕ: полоса')
    TK.button(b, ax + aw - 16 - 100, ay + ah - 38, 100, 'Отмена', 'normal', True)
    return b


def dialog(b, title, aw, ah):
    """a dialog window of Files in the middle of its window (DECOR | DIALOG | SHADOW): its content's corner"""
    ax, ay = 24 + (700 - aw) // 2, 40 + (476 - ah) // 2
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, title, True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    return ax + 1, ay + 25


def ask(b, title, lines, buttons, aw=300):
    """ui's alert (mv_ui_alert): the mark, the text, the buttons from the right, the first the default"""
    ah = 130
    cx, cy = dialog(b, title, aw, ah)
    FR.put(b, TK.mark('disc', (230, 160, 40), 16).resize((28, 28), Image.LANCZOS), cx + 15, cy + 15)
    TK.label(b, cx + 27, cy + 34, '!', WHITE, B)
    for k, t in enumerate(lines):
        TK.label(b, cx + 55, cy + 27 + 18 * k, t)
    for k, t in enumerate(buttons):
        TK.button(b, cx - 1 + aw - 14 - 90 - k * 100, cy - 25 + ah - 40, 90, t, 'normal', True, default=k == 0)


def name_box(b, title, label, text, sel, ok):
    """Новая папка / Переименовать: a label, a field with the name selected (without its extension), Отмена and the action"""
    aw, ah = 380, 132
    cx, cy = dialog(b, title, aw, ah)
    TK.label(b, cx + 16, cy + 24, label)
    TK.field(b, cx + 16, cy + 34, aw - 34, text, 'focus', sel=sel)
    TK.button(b, cx - 1 + aw - 14 - 120, cy - 25 + ah - 40, 120, ok, 'normal', True, default=True)
    TK.button(b, cx - 1 + aw - 14 - 120 - 10 - 100, cy - 25 + ah - 40, 100, 'Отмена', 'normal', True)


def files_dlg(kind):
    b, _ = files_a(kind == 'new')
    if kind == 'new':
        name_box(b, 'Новая папка', 'Имя папки:', 'Новая папка', (0, 11), 'Создать')
    elif kind == 'ren':
        name_box(b, 'Переименовать', 'Новое имя:', 'отчёт за декабрь.txt', (0, 16), 'Переименовать')
    elif kind == 'over':
        ask(b, 'Копирование', ['В «Документы» уже есть', '«readme.txt». Заменить его?'], ['Заменить', 'Пропустить', 'Отмена'], 400)
    else:
        ask(b, 'Корзина', ['Удалить навсегда 5 объектов', 'из корзины?'], ['Удалить', 'Отмена'])
    return b


# ---- settings
ST_TABS = ['Язык и клавиатура', 'Дата и время', 'Рабочий стол', 'О системе']


def kbd_page(b, x, y, w):
    TK.label(b, x, y + 17, 'Язык системы:')
    drop(b, x + 150, y, 200, 'Русский')
    TK.label(b, x, y + 56, 'Раскладки:')
    TK.listbox(b, x + 150, y + 40, 200, 64, [], -1, True)
    TK.rect(b, x + 151, y + 41, 198, 62, WHITE)
    for k, (n, on) in enumerate((('EN — английская (US)', True), ('RU — русская (ЙЦУКЕН)', True), ('UA — украинская', False))):
        TK.check(b, x + 158, y + 44 + 20 * k, n, on)
    TK.label(b, x, y + 134, 'Переключать:')
    for k, n in enumerate(('Ctrl + Shift', 'Alt + Shift', 'Caps Lock')):
        TK.radio(b, x + 150, y + 121 + 24 * k, n, k == 0)
    TK.label(b, x, y + 214, 'Проверка:')
    TK.field(b, x + 150, y + 200, 200, 'Привет, Malvina', 'focus')


def time_page(b, x, y, w, open_zone=False):
    TK.label(b, x, y + 17, 'Дата:')
    spin(b, x + 150, y, 44, '06')
    drop(b, x + 200, y, 110, 'декабря')
    spin(b, x + 316, y, 60, '2026')
    TK.label(b, x, y + 51, 'Время:')
    spin(b, x + 150, y + 34, 44, '18')
    TK.label(b, x + 198, y + 51, ':')
    spin(b, x + 206, y + 34, 44, '01')
    new_mark(b, x + 390, y + 4, 'НОВОЕ: число ▲▼')
    TK.label(b, x, y + 85, 'Часовой пояс:')
    drop(b, x + 150, y + 68, 226, 'UTC+1 — Белград, Варшава', 'focus' if open_zone else 'normal')
    TK.check(b, x, y + 110, 'Часы с секундами в строке сверху', False)
    TK.check(b, x, y + 136, '24 часа', True)
    TK.label(b, x, y + 190, 'Часы общие для всех ядер платы (в MCU), хранятся в UTC.', OFF)
    if open_zone:
        zones = ['UTC−5 — Нью-Йорк', 'UTC±0 — Лондон, Лиссабон', 'UTC+1 — Белград, Варшава', 'UTC+2 — Киев, Афины', 'UTC+3 — Москва, Стамбул',
                 'UTC+4 — Самара, Баку', 'UTC+5 — Екатеринбург', 'UTC+6 — Омск', 'UTC+7 — Новосибирск']
        items = [(z, '', 'hover' if k == 4 else 'checked' if k == 2 else 'normal') for k, z in enumerate(zones)]
        menu(b, x + 150, y + 93, items, w=226, top_arrow=True, bottom_arrow=True)
        new_mark(b, x + 380, y + 100, 'НОВОЕ: длинный список')
        CU.show(b, ARROW, x + 260, y + 93 + 20 + 24 * 4 + 10)


def settings_a(open_zone=False):
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = win(b, 60, 50, 600, 440, 'Настройки', True, buttons=('close',))
    TK.tabs(b, cx + 14, cy + 12, ST_TABS, 1 if open_zone else 0, True, w=cw - 28)
    if open_zone:
        time_page(b, cx + 24, cy + 62, cw - 48, True)
    else:
        kbd_page(b, cx + 24, cy + 62, cw - 48)
    by = cy + ch - 40
    TK.button(b, cx + cw - 14 - 2 * 110 - 10, by, 110, 'Отмена', 'normal', True)
    TK.button(b, cx + cw - 14 - 110, by, 110, 'OK', 'normal', True, default=True)
    topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def settings_b():
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = win(b, 40, 50, 660, 440, 'Настройки — Дата и время', True, buttons=('close',))
    TK.rect(b, cx, cy, 170, ch, SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    icons = ['term', 'clock', 'paint', 'settings']
    for k, n in enumerate(ST_TABS):
        yy = cy + 10 + k * 36
        if k == 1:
            TK.rect(b, cx + 4, yy, 161, 32, ACC)
        DS.put(b, prog_icon(icons[k], 24), cx + 10, yy + 4)
        TK.label(b, cx + 42, yy + 21, clip(n, R, 13, 120), WHITE if k == 1 else TXT)
    TK.label(b, cx + 190, cy + 30, 'Дата и время', TXT, B)
    time_page(b, cx + 190, cy + 50, cw - 210)
    topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def settings_c():
    b = desk()
    dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = win(b, 30, 44, 420, 250, 'Настройки', False, buttons=('close',))
    names = ST_TABS + ['Экран', 'Звук', 'Мышь', 'Dock']
    icons = ['term', 'clock', 'paint', 'settings', 'docs', 'calc', 'files', 'files']
    for k, n in enumerate(names):
        x, y = cx + 8 + (k % 4) * 101, cy + 12 + (k // 4) * 104
        DS.put(b, prog_icon(icons[k], 48), x + 26, y + 6)
        words = n.split(' ', 1) if FR.width(R, 12, n) > 96 else [n]
        for j, t in enumerate(words):
            tw = FR.width(R, 12, t)
            FR.text(b, R, 12, x + 50 - tw // 2, y + 70 + 15 * j, t, TXT)
    ax, ay, aw, ah = 330, 200, 420, 300
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'О системе', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    FR.put(b, DK.small(DK.icon('logo'), 48), ax + 20, ay + 44)
    FR.text(b, B, 18, ax + 84, ay + 66, 'Malvina 0.6', TXT)
    TK.label(b, ax + 84, ay + 86, 'ядро 2026-12-06, ПЛИС 26120601', OFF)
    rows = [('Процессор', 'TG68K (68000), 25 МГц'), ('Плата', 'Karabas Mini G'), ('Память', '4 МБ SRAM: занято 1,3 МБ'),
            ('Видео', '32 МБ SDRAM: занято 2,1 МБ'), ('Диск', '/disk: 16 МБ, свободно 9,8 МБ')]
    yy = ay + 126
    for k, (a, v) in enumerate(rows):
        TK.label(b, ax + 24, yy, a + ':', (90, 96, 106))
        TK.label(b, ax + 130, yy, v)
        if k == 2:
            progress(b, ax + 130, yy + 6, 200, 0.33)
            yy += 18
        yy += 24
    TK.button(b, ax + aw - 14 - 100, ay + ah - 40, 100, 'OK', 'normal', True, default=True)
    topbar(b, 'Настройки', ('Файл', 'Справка'))
    return b


def main():
    sheet('О6.0, эскиз 1: запуск программ (800×600, 1:1; рабочий стол B, Dock 32, рамка B, отделка B)',
          [('A1: щелчок по знаку слева в строке — меню системы', launch_a()),
           ('A2: «Программы» — подменю на месте меню (как утверждено), со значками', launch_a(True)),
           ('B: окно «Программы» — сетка значков 48 (из меню у знака или из Dock)', launch_b()),
           ('C: одно длинное меню у знака: программы, ниже — системное; прокрутка стрелками', launch_c())],
          ['Во всех: в Dock слева от черты — закреплённые (Файлы, Терминал, Настройки), точка — запущена; незакреплённая запущенная (Часы) — тоже слева.',
           'Красные ярлыки «НОВОЕ» — элементов ещё нет в ui / wm (правка OS-API перед кодом); на экране их нет.',
           'Вопрос: где лежат программы и как их находит меню — предлагаю /disk/Программы/*.mvx: имя и значок из заголовка MVX2 (правка 58), без своих файлов-описаний.',
           'Вопрос: «Недавние» и «Перезапуск…» (перезагрузка ОС с вопросом) — нужны ли.',
           'Dock (замечание с платы): значки по ячейкам 32 ровно, черта посередине — внизу сейчас / поправлено, ×3; правка wm в О6.1.'],
          'o6-launch.png', np.concatenate([launch_strip(), dock_fix_strip()]))
    sheet('О6.0, эскиз 2: файловый менеджер «Файлы» (800×600, 1:1)',
          [('A: список со столбцами, слева тома и места, путь сверху, строка состояния', files_a()[0]),
           ('B: то же значками 32; длинное имя — с «…», целиком в подсказке', files_b()),
           ('C: две панели, клавиши F3–F8 внизу (как Norton / FAR)', files_c()),
           ('A: пустая папка, SD2 без карты (серая), идёт копирование', files_d())],
          ['Тома слева: Диск, SD2, RAM со свободным местом; карта вставлена / вынута — SD2 появляется и гаснет (слот dos 28, mv_volume_watch), на столе — значок SD2.',
           'Вид A / B — переключатель в меню «Вид» (можно оба); C — отдельная раскладка. Сортировка — щелчок по заголовку столбца.',
           'Открыть: двойной щелчок / Enter: .mvx — запуск, папка — внутрь, .lua / .sh — в Терминале, .txt — в редакторе (О9; пока — в Терминале через cat).',
           'Вопрос: Корзина на FAT — предлагаю папку .Trash в корне каждого тома (перенос, а не копия; на /ram — удаление сразу, с вопросом).'],
          'o6-files.png')
    sheet('О6.2, эскиз: окна «Файлов», которых не было на эскизе 2 (800×600, 1:1)',
          [('A: Файл ▸ Новая папка (Ctrl+Shift+N): имя выделено целиком', files_dlg('new')),
           ('B: Файл ▸ Переименовать (F2): выделено имя без расширения', files_dlg('ren')),
           ('C: при копировании имя уже есть: вопрос ui с тремя кнопками — окно шире (400)', files_dlg('over')),
           ('D: Файл ▸ Очистить корзину: вопрос ui, как обычно (300)', files_dlg('empty'))],
          ['A, B: окно-диалог посреди окна «Файлов»: подпись, поле (фокус, имя выделено), справа «Создать» / «Переименовать» (Enter), слева от неё «Отмена» (Esc).',
           'Имя уже занято или недопустимо (/ \\ : * ? " < > |) — вопрос ui с одной кнопкой «OK», окно имени остаётся.',
           'C: mv_ui_alert с 3 кнопками сейчас не вмещается в 300 (кнопки 90 + 10): с тремя окно 400, с одной-двумя — 300, как утверждено.',
           'На /ram «В корзину» — сразу удаление, с вопросом D-вида: «Удалить навсегда «x»? На RAM-диске нет корзины.»'],
          'o6-files-dlg.png')
    sheet('О6.0, эскиз 3: настройки (800×600, 1:1)',
          [('A: одно окно с вкладками (элементы уже есть): язык и клавиатура', settings_a()),
           ('B: разделы списком слева со значками, страница справа: дата и время', settings_b()),
           ('C: панель значков, каждый раздел — своё окно; «О системе»', settings_c()),
           ('A: «Дата и время», выбор пояса — длинный список с прокруткой', settings_a(True))],
          ['Язык системы — тексты программ (каталоги locale, mv_str); раскладки — из файлов /disk/System/Keymaps/*.kmap; переключение — Ctrl+Shift, Alt+Shift или Caps Lock.',
           'Часы MCU общие для всех ядер — храним UTC, пояс — только у Мальвины (файл настроек), строка сверху и date показывают местное время.',
           'Настройки — в /disk/System/settings (текст «ключ = значение»), читаются при старте; «Рабочий стол»: фон, секунды в часах, Dock — позже по мере нужды.'],
          'o6-settings.png')


FICONS = ('dir', 'prog', 'lua', 'img', 'doc')     # the files' kinds (by the extension), then the volumes and the trash
VICONS = ('disk', 'sd', 'ram', 'trash')


def emit_icons(path):
    """the icons of Files (sdk/apps/files/ficons.h, committed): 16 of the kinds and the volumes, 32 of the kinds"""
    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    out = ['/* generated by docs/sketches/o6_desk.py --icons (the approved sketch o6-files.png): do not edit.',
           ' * ARGB4444, rows of the side: the kinds ' + ', '.join(FICONS) + '; 16 also the volumes ' + ', '.join(VICONS) + '. */',
           '#define FI_KINDS %d' % len(FICONS), '#define FI_ALL %d' % (len(FICONS) + len(VICONS))]
    for n, items in ((16, [file_icon(k, 16) for k in FICONS] + [vol_icon(k, 16) for k in VICONS]), (32, [file_icon(k, 32) for k in FICONS])):
        out.append('static const uint16_t ficon%d[%d][%d * %d] = {' % (n, len(items), n, n))
        for im in items:
            v = words(im)
            assert v.shape == (n, n)
            out.append('\t{ ' + ', '.join('0x%04X' % int(x) for x in v.flatten()) + ' },')
        out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')
    DS.to4444(DO.app('files', 48)).save(os.path.join(os.path.dirname(path), 'icon.png'))   # the program's own (MVX2)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
