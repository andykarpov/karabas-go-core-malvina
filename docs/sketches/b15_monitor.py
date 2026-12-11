#!/usr/bin/env python3
"""Б1.5 sketch for approval: «Системный монитор», in the approved look (o6_desk.py's desktop, toolkit B):
    b15-monitor.png  A: Процессы; B: Процессы с задачами (меню «Вид»); C: Загрузка (ЦП, память, видео);
                     D: Диски; E: «Снять процесс?» и процесс системы; F: значок, варианты
    python3 docs/sketches/b15_monitor.py  ->  docs/sketches/b15-monitor.png
Everything shown comes from the OS as it is (no new OS-API): mv_task_list / mv_task_info (cpu_us, mem_bytes,
vram_bytes, stack), mv_mem_info, mv_volume_info, mvx2_local_name + the icon of a running program; mv_task_kill."""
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
import o4_desk as DK     # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
DIM = (100, 106, 116)
GREEN = (40, 140, 70)
VIOLET = (130, 80, 170)
MENUS = ('Файл', 'Процесс', 'Вид', 'Справка')
TABS = ['Процессы', 'Загрузка', 'Диски']
WX, WY, WW, WH = 70, 40, 620, 470

_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample
_prog_icon = OD.prog_icon


def _prog_icon_mon(kind, n):
    return mon_icon('A', n) if kind == 'mon' else _prog_icon(kind, n)


OD.prog_icon = _prog_icon_mon


def rtext(b, font, px, rx, y, s, col):
    FR.text(b, font, px, rx - FR.width(font, px, s), y, s, col)


def base(page, menu=None):
    b = OD.desk('Монитор', MENUS)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['files', 'term', 'clock', 'paint', 'mon'])
    cx, cy, cw, ch = OD.win(b, WX, WY, WW, WH, 'Системный монитор', True)
    TK.tabs(b, cx + 10, cy + 10, TABS, page, False, w=cw - 20)
    return b, (cx, cy + 46, cw, ch - 46)


def finish(b, open_menu=None):
    return OD.topbar(b, 'Монитор', MENUS, open_menu=open_menu)


def summary(b, x, y, w, h, s):
    OD.status(b, x, y + h - 24, w, s)


# ------------------------------------------------------------------ the process table (NEW: columns, a header, sort)
PROCS = [   # icon, name, id, cpu %, SRAM KB, video KB, tasks, system
    ('paint', 'Рисовалка', 9986, 31.0, 214, 2878, 2, False),
    ('mon', 'Системный монитор', 13315, 4.2, 96, 1210, 1, False),
    ('sys', 'wm — окна', 258, 3.1, 61, 3840, 2, True),
    ('files', 'Файлы', 8705, 0.4, 142, 1586, 2, False),
    ('clock', 'Часы', 12034, 0.3, 58, 726, 1, False),
    ('term', 'Терминал', 11010, 0.1, 88, 812, 1, False),
    ('sh', 'sh', 11266, 0.0, 63, 0, 1, False),
    ('sys', 'fs — диски', 257, 0.0, 10, 0, 1, True),
    ('sys', 'init', 256, 0.0, 17, 0, 1, True),
]
COLS = [('Имя', None), ('ЦП', 54), ('Память', 76), ('Видео', 76), ('Задач', 52), ('Номер', 62)]


def icon16(kind):
    if kind == 'mon':
        return mon_icon('A', 16)
    if kind == 'sys':
        return DS.to4444(DK.small(DK.icon('logo'), 16))
    if kind == 'sh':
        return OD.prog_icon('term', 16)
    return OD.prog_icon(kind, 16)


def kb(v):
    if v == 0:
        return '—'
    if v >= 1024:
        return ('%.1f МБ' % (v / 1024)).replace('.', ',')
    return '%d КБ' % v


def header(b, x, y, w, sort=1):
    widths = [w - 15 - sum(c for _, c in COLS[1:])] + [c for _, c in COLS[1:]]
    DK.gradv(b, x, y, w - 15, 22, (250, 251, 252), (228, 231, 236))
    TK.rect(b, x, y + 22, w, 1, LINE)
    cx = x
    for k, (n, _) in enumerate(COLS):
        cw = widths[k]
        font = B if k == sort else R
        if k == 0:
            TK.label(b, cx + 8, y + 16, n, (60, 66, 74), font)
        else:
            rtext(b, font, 13, cx + cw - 8, y + 16, n, (60, 66, 74))
            TK.rect(b, cx, y + 3, 1, 16, (200, 204, 210))
        if k == sort:
            mx = cx + 8 + FR.width(font, 13, n) + 4 if k == 0 else cx + cw - 8 - FR.width(font, 13, n) - 14
            FR.put(b, TK.mark('down', (60, 66, 74)).resize((12, 12), Image.LANCZOS), mx, y + 6)
        cx += cw
    return widths


def row(b, x, yy, w, widths, cells, sel, ind=0, ic=None, dim=False):
    if sel:
        TK.rect(b, x, yy, w - 15, 20, ACC)
    tc = WHITE if sel else TXT
    sc = WHITE if sel else DIM if not dim else OFF
    if ic is not None:
        DS.put(b, ic, x + 6 + ind, yy + 2)
    TK.label(b, x + 28 + ind, yy + 15, OD.clip(cells[0], R, 13, widths[0] - 34 - ind), sc if dim else tc)
    cx = x + widths[0]
    for k, s in enumerate(cells[1:], 1):
        rtext(b, R, 13, cx + widths[k] - 8, yy + 15, s, tc if k == 1 and not dim else sc)
        cx += widths[k]


def table(b, x, y, w, h, sel=0):
    TK.rect(b, x, y, w, h, WHITE)
    widths = header(b, x, y, w)
    yy = y + 23
    for k, (ic, n, pid, cpu, mem, vid, nt, sysp) in enumerate(PROCS):
        cpu_s = ('%.1f %%' % cpu).replace('.', ',') if cpu >= 0.1 else '0'
        row(b, x, yy, w, widths, [n, cpu_s, kb(mem), kb(vid), str(nt), str(pid)], k == sel, ic=icon16(ic))
        yy += 20
    TK.scrollbar(b, x + w - 15, y + 23, h - 23, 2, h - 30, True)
    TK.frame(b, x, y, w, h, LINE, cut=False)


def cell_a():
    b, (x, y, w, h) = base(0)
    table(b, x + 10, y + 8, w - 20, h - 76, sel=0)
    TK.button(b, x + w - 10 - 130, y + h - 62, 130, 'Снять процесс…', 'normal', False)
    TK.label(b, x + 12, y + h - 44, 'Рисовалка — /disk/Programs/Paint.mvx', DIM)
    summary(b, x, y, w, h, 'Процессов 9 · задач 12 · ЦП 39 % · память 0,7 из 4 МБ · видео 11 из 32 МБ')
    finish(b)
    return b


# ------------------------------------------------------------------ B: with the tasks (menu «Вид»)
def cell_b():
    b, (x, y, w, h) = base(0)
    tx, ty, tw, th = x + 10, y + 8, w - 20, h - 76
    TK.rect(b, tx, ty, tw, th, WHITE)
    widths = header(b, tx, ty, tw)
    yy = ty + 23
    tri_d = TK.mark('down', DIM).resize((10, 10), Image.LANCZOS)
    tri_r = TK.mark('right', DIM).resize((10, 10), Image.LANCZOS)
    sub = {9986: [('main · ждёт', '0,4 %', 'стек 3,1 / 16 КБ', '9986'), ('загрузка · идёт', '30,6 %', 'стек 5,8 / 8 КБ', '10242')],
           8705: [('main · ждёт', '0,4 %', 'стек 2,7 / 16 КБ', '8705'), ('копирование · ждёт', '0', 'стек 0,9 / 8 КБ', '8961')]}
    for k, (ic, n, pid, cpu, mem, vid, nt, sysp) in enumerate(PROCS[:7]):
        cpu_s = ('%.1f %%' % cpu).replace('.', ',') if cpu >= 0.1 else '0'
        FR.put(b, tri_d if pid in sub else tri_r if nt > 1 else Image.new('RGBA', (1, 1)), tx + 4, yy + 5)
        row(b, tx + 8, yy, tw - 8, [widths[0] - 8] + widths[1:], [n, cpu_s, kb(mem), kb(vid), str(nt), str(pid)], False, ic=icon16(ic))
        yy += 20
        for t in sub.get(pid, []):
            FR.text(b, R, 12, tx + 52, yy + 15, t[0], DIM)
            rtext(b, R, 12, tx + widths[0] + widths[1] - 8, yy + 15, t[1], DIM)
            FR.text(b, R, 12, tx + widths[0] + widths[1] + 10, yy + 15, t[2], DIM)
            rtext(b, R, 12, tx + tw - 15 - 8, yy + 15, t[3], DIM)
            yy += 20
    TK.scrollbar(b, tx + tw - 15, ty + 23, th - 23, 2, (th - 30) * 3 // 4, True)
    TK.frame(b, tx, ty, tw, th, LINE, cut=False)
    TK.button(b, x + w - 10 - 130, y + h - 62, 130, 'Снять процесс…', 'disabled', False)
    summary(b, x, y, w, h, 'Процессов 9 · задач 12 · ЦП 41 % · память 0,7 из 4 МБ · видео 11 из 32 МБ')
    mx = finish(b, 'Вид')
    OD.menu(b, mx, 23, [('Процессы', 'F1', 'checked'), ('Загрузка', 'F2', 'normal'), ('Диски', 'F3', 'normal'), None,
                        ('Показывать задачи', 'Ctrl+T', 'hover'), ('Процессы системы', '', 'checked'), None,
                        ('Обновлять: раз в 1 с', '>', 'normal')], w=250)
    return b


# ------------------------------------------------------------------ C: the load (graphs, NEW)
def series(n, seed, base_v, amp, burst=None):
    v = []
    for i in range(n):
        s = base_v + amp * (0.5 + 0.5 * math.sin(i * 0.37 + seed)) * (0.6 + 0.4 * math.sin(i * 0.11 + seed * 2))
        if burst and burst[0] <= i < burst[1]:
            s = burst[2] + 4 * math.sin(i)
        v.append(max(0, min(100, s)))
    return v


def graph(b, x, y, w, h, vals, col, title, value, sub, top='100 %'):
    TK.rect(b, x, y, w, h, WHITE)
    for k in range(1, 4):
        TK.rect(b, x + 1, y + h * k // 4, w - 2, 1, (236, 238, 242))
    for k in range(1, 6):
        TK.rect(b, x + w * k // 6, y + 1, 1, h - 2, (236, 238, 242))
    n = len(vals)
    pts = [(x + 1 + (w - 3) * i / (n - 1), y + h - 2 - (h - 4) * v / 100) for i, v in enumerate(vals)]
    S = 4
    im = Image.new('RGBA', (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = [((px - x) * S, (py - y) * S) for px, py in pts]
    d.polygon(P + [(P[-1][0], (h - 1) * S), (P[0][0], (h - 1) * S)], fill=col + (60,))
    d.line(P, fill=col + (255,), width=int(1.5 * S))
    im = im.resize((w, h), Image.LANCZOS)
    FR.put(b, im, x, y)
    TK.frame(b, x, y, w, h, LINE, cut=False)
    TK.label(b, x, y - 8, title, TXT, B)
    rtext(b, B, 13, x + w, y - 8, value, col)
    FR.text(b, R, 11, x + 4, y + 12, top, OFF)
    FR.text(b, R, 11, x + 4, y + h - 4, '−60 с', OFF)
    rtext(b, R, 11, x + w - 4, y + h - 4, 'сейчас', OFF)
    if sub:
        FR.text(b, R, 12, x, y + h + 16, sub, DIM)


def bar(b, x, y, w, parts, total_label):
    """a stacked bar: (fraction, colour) parts on the free grey"""
    TK.rect(b, x, y, w, 16, (236, 238, 242))
    xx = x + 1
    for f, c in parts:
        ww = int((w - 2) * f)
        DK.gradv(b, xx, y + 1, ww, 14, tuple(min(255, v + 40) for v in c), c)
        xx += ww
    TK.frame(b, x, y, w, 16, LINE, cut=False)


def cell_c():
    b, (x, y, w, h) = base(1)
    gw = w - 40
    graph(b, x + 20, y + 30, gw, 110, series(60, 1.0, 6, 14, (44, 58, 92)), ACC, 'Процессор', '39 %',
          'TG68K, 25 МГц · больше всех: Рисовалка 31 %')
    graph(b, x + 20, y + 188, gw, 70, series(60, 2.0, 16, 3), GREEN, 'Память (SRAM)', '0,7 из 4 МБ',
          None, top='4 МБ')
    TK.label(b, x + 20, y + 300, 'Видеопамять', TXT, B)
    rtext(b, B, 13, x + 20 + gw, y + 300, '11,0 из 32 МБ', VIOLET)
    bar(b, x + 20, y + 308, gw, [(0.12, (70, 102, 156)), (0.09, VIOLET), (0.12, (150, 120, 190))], '')
    for k, (c, s) in enumerate([((70, 102, 156), 'экран и окна 3,8 МБ'), (VIOLET, 'программы 2,9 МБ'),
                               ((150, 120, 190), 'кэш картинок 4,0 МБ'), ((236, 238, 242), 'свободно 21 МБ')]):
        xx = x + 20 + k * (gw // 4)
        TK.rect(b, xx, y + 334, 10, 10, c)
        TK.frame(b, xx, y + 334, 10, 10, LINE, cut=False)
        FR.text(b, R, 12, xx + 15, y + 344, s, DIM)
    FR.text(b, R, 12, x + 20, y + 366, 'самый большой свободный кусок: SRAM 2,9 МБ, видео 18 МБ', DIM)
    summary(b, x, y, w, h, 'Обновляется раз в секунду · ЦП: доля времени, когда процессор не простаивал')
    finish(b)
    return b


# ------------------------------------------------------------------ D: the volumes
def cell_d():
    b, (x, y, w, h) = base(2)
    vols = [('disk', 'Диск', '/disk', 'FAT16, «MALVINA»', 16.0, 6.2, ACC),
            ('sd', 'SD2', '/sd2', 'FAT32, «KARABAS»', 7580.0, 2130.0, ACC),
            ('ram', 'Память', '/ram', 'RAM', 8.0, 0.4, GREEN)]
    yy = y + 16
    for kind, n, m, fs, tot, used, col in vols:
        DS.put(b, OD.vol_icon(kind, 32), x + 20, yy + 4)
        TK.label(b, x + 64, yy + 14, n, TXT, B)
        FR.text(b, R, 12, x + 64 + FR.width(B, 13, n) + 10, yy + 14, m + ' · ' + fs, DIM)

        def sz(v):
            return ('%.1f ГБ' % (v / 1024)).replace('.', ',') if v >= 1024 else ('%.1f МБ' % v).replace('.', ',')
        rtext(b, R, 13, x + w - 20, yy + 14, 'свободно %s из %s' % (sz(tot - used), sz(tot)), TXT)
        bar(b, x + 64, yy + 22, w - 84, [(used / tot, col)], '')
        yy += 66
    DS.put(b, OD.vol_icon('trash', 32), x + 20, yy + 30)
    TK.label(b, x + 64, yy + 44, 'Корзина', TXT, B)
    FR.text(b, R, 12, x + 64 + FR.width(B, 13, 'Корзина') + 10, yy + 44, '/disk/.Trash · 14 файлов', DIM)
    rtext(b, R, 13, x + w - 20, yy + 44, '1,3 МБ', TXT)
    summary(b, x, y, w, h, 'Двойной щелчок — открыть в «Файлах»')
    finish(b)
    return b


# ------------------------------------------------------------------ E: kill
def cell_e():
    b, (x, y, w, h) = base(0)
    table(b, x + 10, y + 8, w - 20, h - 76, sel=0)
    TK.button(b, x + w - 10 - 130, y + h - 62, 130, 'Снять процесс…', 'normal', False)
    summary(b, x, y, w, h, 'Процессов 9 · задач 12 · ЦП 39 % · память 0,7 из 4 МБ · видео 11 из 32 МБ')
    aw, ah = 360, 140
    ax, ay = WX + (WW - aw) // 2, WY + 120
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, DK.STB, ax, ay, aw, ah, 'Снять процесс', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    FR.put(b, TK.mark('disc', (230, 160, 40), 16).resize((28, 28), Image.LANCZOS), ax + 16, ay + 40)
    TK.label(b, ax + 28, ay + 59, '!', WHITE, B)
    TK.label(b, ax + 56, ay + 52, 'Снять «Рисовалку» (9986)?', TXT, B)
    TK.label(b, ax + 56, ay + 72, 'Несохранённое в ней пропадёт.')
    TK.button(b, ax + aw - 14 - 90, ay + ah - 40, 90, 'Снять', 'normal', True, default=True)
    TK.button(b, ax + aw - 14 - 190, ay + ah - 40, 90, 'Отмена', 'normal', True)
    # another case under it: the system's process selected - the button off, the line says why
    TK.rect(b, x + 1, y + h - 22, w - 2, 0, PAGE)
    bx, by = x + 10, y + h + 34
    TK.rect(b, bx - 9, by - 8, w, 52, (250, 244, 226))
    TK.frame(b, bx - 9, by - 8, w, 52, (226, 206, 150), cut=False)
    FR.text(b, R, 11, bx, by + 4, 'другой случай — выбран процесс системы:', (150, 120, 40))
    FR.put(b, icon16('sys'), bx, by + 14)
    TK.label(b, bx + 22, by + 27, 'fs — диски: процесс системы, снять нельзя', (110, 84, 20))
    TK.button(b, bx + w - 20 - 130, by + 10, 130, 'Снять процесс…', 'disabled', False)
    finish(b)
    return b


# ------------------------------------------------------------------ F: the icon
def mon_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    if var == 'A':      # a dark screen, a green load line
        d.rounded_rectangle(P(3, 5, 29, 27), radius=3 * S, fill=(30, 34, 40, 255), outline=OL, width=int(1.2 * S))
        for gx in (10, 16, 22):
            d.line(P(gx, 8, gx, 24), fill=(60, 70, 80, 255), width=int(0.5 * S))
        d.line(P(6, 21, 9, 19, 12, 20, 15, 13, 18, 16, 21, 10, 24, 14, 26, 12), fill=(120, 230, 120, 255),
               width=int(1.8 * S), joint='curve')
    elif var == 'B':    # a gauge
        d.ellipse(P(3, 4, 29, 30), fill=(250, 250, 252, 255), outline=OL, width=int(1.4 * S))
        d.pieslice(P(6, 7, 26, 27), 150, 270, fill=(150, 210, 150, 255))
        d.pieslice(P(6, 7, 26, 27), 270, 340, fill=(240, 200, 90, 255))
        d.pieslice(P(6, 7, 26, 27), 340, 390, fill=(230, 110, 90, 255))
        d.ellipse(P(10, 11, 22, 23), fill=(250, 250, 252, 255))
        a = math.radians(-35)
        d.line(P(16, 17, 16 + 9 * math.sin(a), 17 - 9 * math.cos(a)), fill=OL, width=int(1.6 * S))
        d.ellipse(P(14.5, 15.5, 17.5, 18.5), fill=OL)
    else:               # bars
        d.rounded_rectangle(P(3, 4, 29, 28), radius=3 * S, fill=(250, 250, 252, 255), outline=OL, width=int(1.2 * S))
        for k, (hh, c) in enumerate(((8, (70, 102, 156)), (14, (70, 102, 156)), (6, (70, 102, 156)), (18, (230, 110, 90)))):
            d.rectangle(P(7 + 5 * k, 25 - hh, 10 + 5 * k, 25), fill=c + (255,))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 330, 'Значок «Системный монитор»', True, ('close',))
    names = {'A': 'A: экран, линия загрузки', 'B': 'B: стрелочный прибор', 'C': 'C: столбики'}
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 180
        DS.put(b, mon_icon(var, 48), x + 40, cy + 30)
        DS.put(b, mon_icon(var, 24), x + 100, cy + 42)
        DS.put(b, mon_icon(var, 16), x + 132, cy + 46)
        FR.text(b, R, 12, x, cy + 104, names[var], TXT)
    TK.label(b, cx + 30, cy + 160, 'В «Программах» рядом с Терминалом и Часами:')
    row_ = [('term', 'Терминал'), ('clock', 'Часы')]
    for k, (kind, nm) in enumerate(row_):
        DS.put(b, OD.prog_icon(kind, 48), cx + 40 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 40 + k * 100 + 24 - FR.width(R, 12, nm) // 2, cy + 252, nm, TXT)
    for k, var in enumerate('ABC'):
        DS.put(b, mon_icon(var, 48), cx + 240 + k * 100, cy + 186)
        FR.text(b, R, 12, cx + 240 + k * 100 + 24 - FR.width(R, 12, var) // 2, cy + 252, var, TXT)
    return b


def main():
    OD.sheet('Б1.5: «Системный монитор» (800×600, 1:1)',
             [('A: Процессы — значок, имя, ЦП, память, видео, задачи, номер', cell_a()),
              ('B: Вид → «Показывать задачи»: процесс раскрывается', cell_b()),
              ('C: Загрузка — ЦП и SRAM за 60 с, видеопамять по частям', cell_c()),
              ('D: Диски — тома, свободно / всего, корзина', cell_d()),
              ('E: «Снять процесс?»; процесс системы снять нельзя', cell_e()),
              ('F: значок, три варианта', cell_f())],
             ['Окно 620×470, размер меняется (таблица и графики растягиваются); вкладки F1 / F2 / F3; вкладка, задачи, частота — в /disk/System/Settings/monitor.cfg.',
              'Данные: mv_task_list / mv_task_info, mv_mem_info, mv_volume_info; снять — mv_task_kill (процесс — со всем деревом, как О5.5).',
              'НУЖНО OS-API (на одобрение): (1) mv_task_info: reserved[0] -> flags, MV_TASK_F_SYSTEM — задача системы (снять нельзя), размер тот же;',
              '    (2) слот exec 50 int32_t mv_proc_path(mv_tid_t p, char *buf, uint32_t n) — файл работающей программы (сейчас внутренний __mv_proc_path wm): по нему имя на языке и значок (mvx2_info).',
              'ЦП процесса — прирост cpu_us его задач за секунду; общий ЦП — сумма по всем (простой = остальное). Сам монитор раз в секунду: ~1–4 % на 25 МГц (замерю).',
              'Таблица: щелчок по заголовку — сортировка (по ЦП, по убыванию — сначала); выбор держится за номер процесса, не за строку; Delete — «Снять процесс…».',
              'Процесс — значок и имя программы на языке системы; без значка (init, fs, wm, sh) — по имени задачи. «Процессы системы» в меню «Вид» можно скрыть.',
              'Видеопамять: экран и окна (vram_bytes задач wm) / программы (vram_bytes остальных) / система и кэш (занято минус эти два) — без нового API.',
              'Диски: размер — сразу, свободное место на FAT32 может считаться секунды при первом открытии: «считаю…» в строке тома, окно не стоит; нет носителя в SD2 — строка серая.',
              'Окно монитора само держит ~1–2 % ЦП; на вкладке «Загрузка» графики дорисовываются сдвигом (mv_copy), а не целиком.'],
             'b15-monitor.png')


if __name__ == '__main__':
    main()
