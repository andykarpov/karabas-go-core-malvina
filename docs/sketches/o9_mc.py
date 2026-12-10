#!/usr/bin/env python3
"""О9 sketch for approval: Malvina Commander, a two-panel file manager in the terminal (term, theme A).
The terminal's real grid and palette: cells 8 x 16 of Liberation Mono 13 (baseline 12), 4 pixels of margin,
80 x 25 (the terminal's size at the start) and 97 x 29 (maximised: the windows' field 800 x 512 less the title).
Colours: only ANSI 0-15 of the terminal's theme A (the palette as in sdk/apps/term/term.c), so what is drawn here is
what the terminal can show. Variants of the look:
    A  the terminal's own dark page, cyan frames, the cursor bar blue (no palette change)
    B  NC / Far blue: panels on dark blue - needs ANSI 4 (blue) darker in the terminal's palette (#24407C, was
       #6C9CE8: white on it is unreadable); shown both ways
Screens: the panels, F9's menu, F5's copy question and its progress, F8 delete, Alt+F1 the volumes, F3 the viewer,
F4 the editor, F2 the user's menu, the panels maximised.

    python3 docs/sketches/o9_mc.py  ->  docs/sketches/o9-mc.png
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
L = '/usr/share/fonts/truetype/liberation/'
FR = ImageFont.truetype(L + 'LiberationMono-Regular.ttf', 13)
FB = ImageFont.truetype(L + 'LiberationMono-Bold.ttf', 13)
UI = ImageFont.truetype(L + 'LiberationSans-Bold.ttf', 15)
UIR = ImageFont.truetype(L + 'LiberationSans-Regular.ttf', 13)
CW, CH, BASE, PAD = 8, 16, 12, 4

PAL = [(0x1E, 0x22, 0x28), (0xE0, 0x6C, 0x6C), (0x8C, 0xC8, 0x6E), (0xE0, 0xB8, 0x5C), (0x6C, 0x9C, 0xE8), (0xC0, 0x84, 0xD8),
       (0x5C, 0xC0, 0xC8), (0xD0, 0xD4, 0xDA), (0x5A, 0x62, 0x6E), (0xFF, 0x8C, 0x8C), (0xAC, 0xE8, 0x8E), (0xFF, 0xD8, 0x7C),
       (0x8C, 0xBC, 0xFF), (0xE0, 0xA4, 0xF8), (0x7C, 0xE0, 0xE8), (0xFF, 0xFF, 0xFF)]
DARKBLUE = (0x24, 0x40, 0x7C)


class Scr:
    def __init__(self, cols, rows, bg=0, fg=7, pal=None):
        self.c, self.r = cols, rows
        self.pal = list(pal or PAL)
        self.cell = [[(' ', fg, bg, False) for _ in range(cols)] for _ in range(rows)]
        self.cur = None

    def put(self, x, y, s, fg=7, bg=0, b=False):
        for i, ch in enumerate(s):
            if 0 <= x + i < self.c and 0 <= y < self.r:
                self.cell[y][x + i] = (ch, fg, bg, b)

    def fill(self, x, y, w, h, bg, fg=7):
        for yy in range(y, y + h):
            self.put(x, yy, ' ' * w, fg, bg)

    def box(self, x, y, w, h, fg, bg, double=True, title=None, tfg=None, tbg=None):
        a = '╔═╗║╚╝' if double else '┌─┐│└┘'
        self.put(x, y, a[0] + a[1] * (w - 2) + a[2], fg, bg)
        for yy in range(y + 1, y + h - 1):
            self.put(x, yy, a[3], fg, bg)
            self.put(x + 1, yy, ' ' * (w - 2), fg, bg)
            self.put(x + w - 1, yy, a[3], fg, bg)
        self.put(x, y + h - 1, a[4] + a[1] * (w - 2) + a[5], fg, bg)
        if title:
            t = ' ' + title + ' '
            self.put(x + (w - len(t)) // 2, y, t, tfg if tfg is not None else fg, tbg if tbg is not None else bg, True)

    def hline(self, x, y, w, fg, bg, l='╟', m='─', r='╢'):
        self.put(x, y, l + m * (w - 2) + r, fg, bg)

    def image(self):
        im = Image.new('RGB', (2 * PAD + self.c * CW, 2 * PAD + self.r * CH), self.pal[0])
        d = ImageDraw.Draw(im)
        for y in range(self.r):
            for x in range(self.c):
                ch, fg, bg, b = self.cell[y][x]
                px, py = PAD + x * CW, PAD + y * CH
                d.rectangle((px, py, px + CW - 1, py + CH - 1), fill=self.pal[bg])
                if ch in '─═':
                    yy = py + 7 if ch == '─' else py + 6
                    d.rectangle((px, yy, px + CW - 1, yy), fill=self.pal[fg])
                    if ch == '═':
                        d.rectangle((px, yy + 2, px + CW - 1, yy + 2), fill=self.pal[fg])
                elif ch != ' ':
                    d.text((px, py + BASE), ch, font=FB if b else FR, fill=self.pal[fg], anchor='ls')
        if self.cur:
            x, y = self.cur
            px, py = PAD + x * CW, PAD + y * CH
            d.rectangle((px, py, px + CW - 1, py + CH - 1), fill=self.pal[7])
            ch = self.cell[y][x][0]
            if ch != ' ':
                d.text((px, py + BASE), ch, font=FR, fill=self.pal[0], anchor='ls')
        return im


# ---------------------------------------------------------------- the content
LEFT = [('..', 'ВВЕРХ', '', True), ('Documents', 'ПАПКА', '09.12.26', True), ('Programs', 'ПАПКА', '09.12.26', True),
        ('System', 'ПАПКА', '09.12.26', True), ('.Trash', 'ПАПКА', '08.12.26', True), ('AUTORUN.MVX', '41 220', '09.12.26', False),
        ('hello.lua', '74', '07.12.26', False), ('notes.txt', '1 532', '06.12.26', False), ('readme.md', '3 108', '06.12.26', False),
        ('demo.sh', '27', '05.12.26', False), ('lua.mvx', '187 904', '09.12.26', False)]
RIGHT = [('..', 'ВВЕРХ', '', True), ('Звуки', 'ПАПКА', '09.12.26', True), ('Картинки', 'ПАПКА', '09.12.26', True),
         ('Папка', 'ПАПКА', '07.12.26', True), ('big.bin', '1 048 576', '07.12.26', False), ('demo.sh', '27', '07.12.26', False),
         ('hello.lua', '74', '07.12.26', False), ('readme.txt', '112', '07.12.26', False)]


def look(var):
    """the colours of a variant: panel bg / fg, frame, dir, exe, cursor bg / fg, selected, header, keys"""
    if var == 'A':
        return dict(pbg=0, pfg=7, fr=6, dir=15, exe=10, cbg=4, cfg=0, sel=11, hfg=11, path_on=(0, 6), path_off=(6, 0),
                    info=8, num=7, kbg=6, kfg=0, cmd=4, mbg=6, mfg=0)
    return dict(pbg=4, pfg=14, fr=14, dir=15, exe=10, cbg=6, cfg=0, sel=11, hfg=11, path_on=(0, 6), path_off=(14, 4),
                info=14, num=7, kbg=6, kfg=0, cmd=4, mbg=6, mfg=0)


def panel(s, x, y, w, h, path, rows, k, active, C, sel=(), free='12,3 МБ свободно из 16 МБ'):
    s.box(x, y, w, h, C['fr'], C['pbg'])
    t = ' ' + path + ' '
    pf, pb = C['path_on'] if active else C['path_off']
    s.put(x + (w - len(t)) // 2, y, t, pf, pb, True)
    nw = w - 2 - 1 - 9 - 1 - 8
    s.put(x + 1, y + 1, 'Имя'.center(nw), C['hfg'], C['pbg'], True)
    s.put(x + 1 + nw, y + 1, '│', C['fr'], C['pbg'])
    s.put(x + 2 + nw, y + 1, 'Размер'.center(9), C['hfg'], C['pbg'], True)
    s.put(x + 11 + nw, y + 1, '│', C['fr'], C['pbg'])
    s.put(x + 12 + nw, y + 1, 'Дата'.center(8), C['hfg'], C['pbg'], True)
    body = h - 6
    for i in range(body):
        yy = y + 2 + i
        s.put(x + 1 + nw, yy, '│', C['fr'], C['pbg'])
        s.put(x + 11 + nw, yy, '│', C['fr'], C['pbg'])
        if i >= len(rows):
            continue
        n, sz, dt, d = rows[i]
        fg = C['sel'] if n in sel else C['dir'] if d else C['exe'] if n.lower().endswith(('.mvx', '.sh', '.lua')) else C['pfg']
        bg = C['pbg']
        if i == k and active:
            fg, bg = (C['sel'] if n in sel else C['cfg']), C['cbg']
        nm = (n if not d or n == '..' else n)
        s.put(x + 1, yy, nm[:nw].ljust(nw), fg, bg, d and n != '..')
        s.put(x + 2 + nw, yy, sz.rjust(9), fg, bg)
        s.put(x + 12 + nw, yy, dt.rjust(8), fg, bg)
        if i == k and active:
            s.put(x + 1 + nw, yy, '│', C['cfg'] if C['cbg'] != C['pbg'] else C['fr'], bg)
            s.put(x + 11 + nw, yy, '│', C['cfg'] if C['cbg'] != C['pbg'] else C['fr'], bg)
            s.put(x + 2 + nw, yy, sz.rjust(9), fg, bg)
    s.hline(x, y + h - 4, w, C['fr'], C['pbg'])
    for c in (x + 1 + nw, x + 11 + nw):
        s.put(c, y + h - 4, '┴', C['fr'], C['pbg'])
    n, sz, dt, d = rows[k] if k < len(rows) else ('', '', '', False)
    info = '..' if n == '..' else n + '  ' + (sz if not d else 'папка') + '  ' + dt + ' 18:42'
    s.put(x + 1, y + h - 3, info.ljust(w - 2)[:w - 2], C['info'] if C['info'] != C['pbg'] else 7, C['pbg'])
    if sel:
        tot = 'Выбрано %d: %s байт' % (len(sel), '4 714')
        s.put(x + (w - len(tot) - 2) // 2, y + h - 4, ' ' + tot + ' ', C['sel'], C['pbg'], True)
    s.put(x + 1, y + h - 2, free.center(w - 2)[:w - 2], C['info'] if C['info'] != C['pbg'] else 8, C['pbg'])


KEYS = [('1', 'Помощь'), ('2', 'Меню'), ('3', 'Просм'), ('4', 'Правка'), ('5', 'Копия'), ('6', 'Перен'), ('7', 'Папка'),
        ('8', 'Удал'), ('9', 'МенюП'), ('10', 'Выход')]


def keybar(s, y, C, keys=KEYS):
    w = s.c // len(keys)
    x = 0
    for i, (n, t) in enumerate(keys):
        ww = w if i < len(keys) - 1 else s.c - x
        s.put(x, y, n, C['num'], 0)
        s.put(x + len(n), y, t.ljust(ww - len(n))[:ww - len(n)], C['kfg'], C['kbg'])
        x += ww


MENUS = ['Левая', 'Файл', 'Команды', 'Настройки', 'Правая']


def menubar(s, C, open_=-1):
    s.fill(0, 0, s.c, 1, C['mbg'])
    x = 2
    pos = []
    for i, m in enumerate(MENUS):
        fg, bg = (15, 0) if i == open_ else (C['mfg'], C['mbg'])
        s.put(x, 0, ' ' + m + ' ', fg, bg)
        pos.append(x)
        x += len(m) + 4
    return pos


def base(var, cols=80, rows=25, sel=(), menu=False):
    C = look(var)
    pal = list(PAL)
    if var == 'B':
        pal[4] = DARKBLUE
    s = Scr(cols, rows, pal=pal)
    top = 1 if menu else 0
    if menu:
        menubar(s, C)
    h = rows - 2 - top
    lw = cols // 2
    panel(s, 0, top, lw, h, '/disk', LEFT, 6, True, C, sel)
    panel(s, lw, top, cols - lw, h, '/disk/Documents', RIGHT, 0, False, C)
    s.put(0, rows - 2, '/disk> ', 12, 0, True)
    s.cur = (7, rows - 2)
    keybar(s, rows - 1, C)
    return s, C


def dialog(s, w, h, title, C, y=None):
    x = (s.c - w) // 2
    y = (s.r - h) // 2 - 1 if y is None else y
    s.fill(x - 1, y, w + 2, h, 7)
    s.box(x, y, w, h, 0, 7, True, title, 0, 7)
    for yy in range(y + 1, y + h + 1):           # the shadow
        for xx in (x + w + 1, x + w + 2):
            if xx < s.c and yy < s.r:
                ch = s.cell[yy][xx]
                s.cell[yy][xx] = (ch[0], 8, 0, False)
    for xx in range(x + 1, x + w + 3):
        if xx < s.c and y + h < s.r:
            ch = s.cell[y + h][xx]
            s.cell[y + h][xx] = (ch[0], 8, 0, False)
    return x, y


def button(s, x, y, t, on=False):
    s.put(x, y, '[ ' + t + ' ]', 15 if on else 0, 4 if on else 7, on)


def scr_copy(var):
    s, C = base(var, sel=('notes.txt', 'readme.md', 'hello.lua'))
    x, y = dialog(s, 56, 9, 'Копирование', C)
    s.put(x + 3, y + 2, 'Копировать 3 файла (4 714 байт) в:', 0, 7)
    s.put(x + 3, y + 3, '/disk/Documents/'.ljust(50), 0, 6)
    s.put(x + 3, y + 4, '[x] сохранять время файлов', 0, 7)
    s.hline(x, y + 6, 56, 0, 7)
    button(s, x + 14, y + 7, 'Копировать', True)
    button(s, x + 33, y + 7, 'Отмена')
    return s


def scr_progress(var):
    s, C = base(var, sel=('notes.txt', 'readme.md', 'hello.lua'))
    x, y = dialog(s, 56, 9, 'Копирование', C)
    s.put(x + 3, y + 2, 'readme.md', 0, 7)
    s.put(x + 3, y + 3, '→ /disk/Documents/readme.md', 0, 7)
    s.put(x + 3, y + 4, '█' * 30 + '░' * 20, 4, 7)
    s.put(x + 3, y + 5, 'Файл 2 из 3 · 3 108 из 4 714 байт · 66 %', 0, 7)
    button(s, x + 23, y + 7, 'Стоп')
    return s


def scr_delete(var):
    s, C = base(var)
    x, y = dialog(s, 46, 8, 'Удаление', C)
    s.put(x + 3, y + 2, 'Убрать в корзину файл', 0, 7)
    s.put(x + 3, y + 3, 'AUTORUN.MVX?', 0, 7, True)
    s.put(x + 3, y + 4, '(Shift+F8 — удалить насовсем)', 8, 7)
    s.hline(x, y + 5, 46, 0, 7)
    button(s, x + 8, y + 6, 'В корзину', True)
    button(s, x + 25, y + 6, 'Отмена')
    return s


def scr_menu(var):
    s, C = base(var, menu=True)
    pos = menubar(s, C, 1)
    x = pos[1]
    items = [('Просмотр', 'F3'), ('Правка', 'F4'), ('Копировать', 'F5'), ('Перенести', 'F6'), ('Новая папка', 'F7'),
             ('Удалить', 'F8'), None, ('Выбрать группу', 'Серый +'), ('Снять выбор', 'Серый −'), ('Обратить выбор', 'Серый *'),
             None, ('Открыть с помощью…', 'Shift+Enter'), ('Свойства', 'Ctrl+L')]
    w = 34
    s.box(x - 1, 1, w, len(items) + 2, 0, 7, False)
    for i, it in enumerate(items):
        yy = 2 + i
        if it is None:
            s.hline(x - 1, yy, w, 0, 7, '├', '─', '┤')
            continue
        on = i == 2
        fg, bg = (15, 4) if on else (0, 7)
        s.put(x, yy, (' ' + it[0]).ljust(w - 2 - len(it[1]) - 1) + it[1] + ' ', fg, bg)
    return s


def scr_vols(var):
    s, C = base(var)
    x, y = 3, 4
    s.fill(x - 1, y, 42, 7, 7)
    s.box(x, y, 40, 7, 0, 7, True, 'Левая панель', 0, 7)
    rows = [('1', '/disk', 'Диск', '12,3 МБ из 16'), ('2', '/sd2', 'SD2', '1,7 ГБ из 7,4'), ('3', '/ram', 'Память', '3,9 МБ из 4')]
    for i, r in enumerate(rows):
        on = i == 0
        fg, bg = (15, 4) if on else (0, 7)
        s.put(x + 1, y + 2 + i, (' %s  %-6s %-7s %s' % r).ljust(38), fg, bg, on)
    s.put(x + 1, y + 5, ' Alt+F1, без Alt — Ctrl+1'.ljust(38), 8, 7)
    return s


VIEW = ['Это текстовый файл Malvina OS.', 'Открой меня двойным щелчком: cat в Терминале.', '',
        '# Malvina Commander', '', 'Две панели, клавиатура прежде всего:', '  F3  просмотр      F4  правка',
        '  F5  копия        F6  перенос / имя', '  F7  папка        F8  в корзину', '  Ctrl+O  панели прочь (вывод программ)',
        '  Alt+F1 / Alt+F2  тома слева / справа', '', 'Строки длиннее экрана переносятся (F2) или режутся.', '',
        'Шестнадцатеричный вид — F4.']


def scr_view(var):
    C = look(var)
    s = Scr(80, 25)
    s.fill(0, 0, 80, 1, 6)
    s.put(0, 0, ' /disk/readme.md', 0, 6, True)
    s.put(46, 0, 'UTF-8   строка 1 / 15   100 %', 0, 6)
    for i, l in enumerate(VIEW):
        s.put(0, 1 + i, l, 7, 0, l.startswith('#'))
    keybar(s, 24, C, [('1', 'Помощь'), ('2', 'Перен'), ('3', 'Выход'), ('4', 'Hex'), ('5', ''), ('6', 'Правка'),
                      ('7', 'Поиск'), ('8', 'Кодир'), ('9', ''), ('10', 'Выход')])
    return s


def scr_edit(var):
    C = look(var)
    s = Scr(80, 25)
    s.fill(0, 0, 80, 1, 6)
    s.put(0, 0, ' /disk/hello.lua *', 0, 6, True)
    s.put(52, 0, 'стр 3  кол 11   Вставка', 0, 6)
    src = ['print("Привет из Lua!")', 'for i = 1, 3 do', '  print(i * 10)', 'end', '']
    for i, l in enumerate(src):
        s.put(0, 1 + i, l, 7, 0)
    s.cur = (10, 3)
    keybar(s, 24, C, [('1', 'Помощь'), ('2', 'Сохр'), ('3', 'Выдел'), ('4', ''), ('5', 'Копия'), ('6', 'Перен'),
                      ('7', 'Поиск'), ('8', 'Удал'), ('9', ''), ('10', 'Выход')])
    return s


def scr_user(var):
    s, C = base(var)
    x, y = dialog(s, 44, 9, 'Меню пользователя', C)
    rows = [('l', 'Запустить в Lua', '(lua %f)'), ('s', 'Выполнить как sh', '(sh %f)'), ('t', 'Последние 20 строк', '(tail)'),
            ('d', 'Место на томах', '(df)')]
    for i, (k, t, c) in enumerate(rows):
        on = i == 0
        fg, bg = (15, 4) if on else (0, 7)
        s.put(x + 2, y + 2 + i, (' ' + k + '  ' + t).ljust(26) + c.ljust(14), fg, bg)
    s.put(x + 2, y + 7, 'файл: /disk/System/Settings/mc.menu', 8, 7)
    return s


def label(im, text, sub=''):
    out = Image.new('RGB', (im.width, im.height + 44), (0xEE, 0xEF, 0xF1))
    out.paste(im, (0, 44))
    d = ImageDraw.Draw(out)
    d.text((6, 4), text, font=UI, fill=(0x1E, 0x22, 0x28))
    d.text((6, 24), sub, font=UIR, fill=(0x50, 0x56, 0x60))
    return out


def main():
    tiles = [
        label(base('A')[0].image(), 'A1 · панели (тема терминала)', 'курсор — синяя полоса, папки белые жирные, программы зелёные'),
        label(base('B')[0].image(), 'B1 · панели «как NC / Far»', 'нужен тёмный синий ANSI 4 в палитре терминала (#24407C)'),
        label(base('A', menu=True)[0].image(), 'A2 · строка меню всегда видна', 'вариант: меню только по F9 (как в A1)'),
        label(scr_menu('A').image(), 'A3 · F9 — меню «Файл»', 'стрелки, Enter, Esc; буквы-ускорители позже'),
        label(scr_copy('A').image(), 'A4 · F5 — копирование выбранных', 'Ins / пробел выбирают (жёлтые); куда — путь другой панели'),
        label(scr_progress('A').image(), 'A5 · ход копирования', 'общий код с «Файлами»: те же вопросы о занятых именах'),
        label(scr_delete('A').image(), 'A6 · F8 — в корзину', 'Shift+F8 — насовсем; корзина та же, что у «Файлов»'),
        label(scr_vols('A').image(), 'A7 · Alt+F1 — тома левой панели', 'стенд не держит Alt: то же Ctrl+1 / Ctrl+2'),
        label(scr_view('A').image(), 'A8 · F3 — просмотр', 'текст UTF-8, перенос строк F2, шестнадцатеричный F4, поиск F7'),
        label(scr_edit('A').image(), 'A9 · F4 — правка', 'простой редактор; ядро без вызовов ОС — для Блокнота и О12'),
        label(scr_user('A').image(), 'A10 · F2 — меню пользователя', 'команды из mc.menu, %f — файл под курсором'),
    ]
    big = label(base('A', 97, 29)[0].image(), 'A11 · окно развёрнуто: 97 × 29', 'колонки панелей растут, имена длиннее')
    W = 2 * tiles[0].width + 30
    rows = (len(tiles) + 1) // 2
    H = rows * (tiles[0].height + 20) + big.height + 70
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'О9 · Malvina Commander — эскиз (терминал 80 × 25, клетка 8 × 16, палитра темы A терминала)',
           font=UI, fill=(0x1E, 0x22, 0x28))
    y0 = 40
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), y0 + (i // 2) * (t.height + 20)))
    sheet.paste(big, (10, y0 + rows * (tiles[0].height + 20)))
    sheet.save(os.path.join(HERE, 'o9-mc.png'), optimize=True)
    print('o9-mc.png', sheet.size)


if __name__ == '__main__':
    main()
