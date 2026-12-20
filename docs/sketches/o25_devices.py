#!/usr/bin/env python3
"""О25 sketch for approval: «Проверка устройств», the Sound page's new line, «О системе» with the board, in the approved look:
    python3 docs/sketches/o25_devices.py  ->  docs/sketches/o25-devices.png
E pastes the machine's frame of Settings (build/sdk/o4/setsnd_s1.png, make -C sdk o7set)."""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import b15_monitor as M  # noqa: E402
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, ACC, LINE = TK.TXT, TK.ACC, TK.LINE
WHITE, DIM, GREEN = (255, 255, 255), (100, 106, 116), (40, 140, 70)
IDLE, PAD = (222, 226, 232), (244, 245, 248)
LED = {0: (52, 56, 62), 1: (235, 60, 50), 2: (245, 200, 40), 3: (70, 200, 80)}
NAME = 'Проверка устройств'
MENUS = ('Файл', 'Справка')
TABS = ['Геймпады и кнопки', 'MIDI', 'LED-матрица', 'Порт USB']
WX, WY, WW, WH = 110, 60, 560, 440


def dev_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    if var in 'AC':      # a gamepad
        c = (70, 102, 156, 255)
        oy = 0 if var == 'A' else -5
        for x in (8.5, 23.5):
            d.ellipse(P(x - 7, 10 + oy, x + 7, 25 + oy), fill=c, outline=OL, width=int(1.2 * S))
        d.rectangle(P(8, 10.6 + oy, 24, 20 + oy), fill=c)
        d.line(P(8, 10.6 + oy, 24, 10.6 + oy), fill=OL, width=int(1.2 * S))
        d.line(P(13, 20.4 + oy, 19, 20.4 + oy), fill=OL, width=int(1.2 * S))
        d.rectangle(P(5, 15.4 + oy, 12, 17.8 + oy), fill=(240, 242, 246, 255))
        d.rectangle(P(7.3, 13 + oy, 9.7, 20.2 + oy), fill=(240, 242, 246, 255))
        for x, y, k in ((21, 18, (235, 80, 70)), (25.4, 15.4, (90, 200, 100))):
            d.ellipse(P(x - 1.9, y - 1.9 + oy, x + 1.9, y + 1.9 + oy), fill=k + (255,))
        if var == 'C':   # and a tick over it
            d.ellipse(P(17, 17, 31, 31), fill=(40, 150, 80, 255), outline=(255, 255, 255, 255), width=int(1.2 * S))
            d.line(P(20.4, 24.2, 23.2, 27, 27.8, 21.2), fill=(255, 255, 255, 255), width=int(2.2 * S), joint='curve')
    else:                # the LED matrix with a smile
        d.rounded_rectangle(P(3, 3, 29, 29), radius=3 * S, fill=(30, 33, 38, 255), outline=OL, width=S)
        pic = ['.......', '.g...g.', '.g...g.', '.......', 'r.....r', '.r...r.', '..yyy..']
        col = {'.': (62, 66, 74), 'g': LED[3], 'r': LED[1], 'y': LED[2]}
        for y, l in enumerate(pic):
            for x, c in enumerate(l):
                cx, cy = 5.9 + 3.37 * x, 5.9 + 3.37 * y
                d.ellipse(P(cx - 1.3, cy - 1.3, cx + 1.3, cy + 1.3), fill=col[c] + (255,))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


_prev = OD.prog_icon
OD.prog_icon = lambda kind, n: dev_icon('A', n) if kind == 'dev' else _prev(kind, n)


def base(page):
    b = OD.desk(NAME, MENUS, sd2=True)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['files', 'dev'])
    cx, cy, cw, ch = OD.win(b, WX, WY, WW, WH, NAME, True, ('min', 'close'))
    TK.tabs(b, cx + 10, cy + 10, TABS, page, False, w=cw - 20)
    return b, cx, cy + 46, cw, ch - 46


def key(b, x, y, w, h, s, on):
    TK.rect(b, x, y, w, h, ACC if on else IDLE)
    TK.frame(b, x, y, w, h, (36, 56, 92) if on else LINE, cut=False)
    if s:
        FR.text(b, B, 12, x + (w - FR.width(B, 12, s)) // 2, y + h // 2 + 4, s, WHITE if on else DIM)


def pad(b, x, y, n, st, held):
    TK.rect(b, x, y, 260, 206, PAD)
    TK.frame(b, x, y, 260, 206, LINE, cut=False)
    TK.label(b, x + 12, y + 22, 'Геймпад %d' % n, TXT, B)
    M.rtext(b, R, 12, x + 248, y + 22, 'подключён' if st else 'не подключён', GREEN if st else DIM)
    for s, dx, dy in (('↑', 30, 0), ('↓', 30, 60), ('←', 0, 30), ('→', 60, 30)):
        key(b, x + 14 + dx, y + 46 + dy, 28, 28, s, s in held)
    for k, s in enumerate('XYZABC'):
        key(b, x + 140 + 36 * (k % 3), y + 54 + 38 * (k // 3), 30, 30, s, s in held)
    key(b, x + 14, y + 160, 90, 24, 'Start', 'Start' in held)
    key(b, x + 140, y + 160, 102, 24, 'Mode', 'Mode' in held)


def cell_a():
    b, x, y, w, h = base(0)
    pad(b, x + 12, y + 6, 1, True, ('→', 'A', 'B'))
    pad(b, x + 284, y + 6, 2, False, ())
    TK.label(b, x + 12, y + 240, 'Кнопки платы', TXT, B)
    for k in range(2):
        key(b, x + 12 + 60 * k, y + 250, 50, 26, str(k + 1), k == 1)
    TK.label(b, x + 284, y + 240, 'Кнопки LED-матрицы', TXT, B)
    for k in range(4):
        key(b, x + 284 + 60 * k, y + 250, 50, 26, str(k + 1), False)
    FR.text(b, R, 12, x + 12, y + 304, 'Геймпад, подключённый до включения, появится после первого нажатия.', DIM)
    FR.text(b, R, 12, x + 12, y + 322, 'Кнопки платы приходят, если в настройках прошивки им задано «core».', DIM)
    OD.status(b, x, y + h - 24, w, 'Karabas Mini G · ядро 26122101 · есть всё: геймпады, MIDI, матрица, порт, кнопки')
    OD.topbar(b, NAME, MENUS)
    return b


def keys(b, x, y, held, octs=4):
    ww, wh, bw, bh = 18, 74, 11, 46
    whites = [0, 2, 4, 5, 7, 9, 11]
    for o in range(octs):
        for k, n in enumerate(whites):
            on = 36 + 12 * o + n in held
            xx = x + (o * 7 + k) * ww
            TK.rect(b, xx, y, ww, wh, (170, 196, 236) if on else WHITE)
            TK.frame(b, xx, y, ww + 1, wh, LINE, cut=False)
        FR.text(b, R, 11, x + o * 7 * ww + 3, y + wh - 5, 'C%d' % (o + 2), DIM)
    for o in range(octs):
        for k, n in ((0, 1), (1, 3), (3, 6), (4, 8), (5, 10)):
            on = 36 + 12 * o + n in held
            TK.rect(b, x + (o * 7 + k + 1) * ww - bw // 2, y, bw, bh, ACC if on else (40, 44, 50))


def cell_b():
    b, x, y, w, h = base(1)
    TK.label(b, x + 12, y + 20, 'Приём: USB-клавиатура и компьютер', TXT, B)
    keys(b, x + 27, y + 32, (60, 63, 67))
    X, Y, W2, H2 = x + 12, y + 118, w - 24, 150
    TK.rect(b, X, Y, W2, H2, WHITE)
    for k, (t, m, s) in enumerate((('18:01:07', '90 3C 64', 'нота C4, громкость 100, канал 1'),
                                   ('18:01:07', '90 3F 5A', 'нота D#4, громкость 90, канал 1'),
                                   ('18:01:08', '90 43 60', 'нота G4, громкость 96, канал 1'),
                                   ('18:01:08', 'E0 00 48', 'высота тона +1024, канал 1'),
                                   ('18:01:09', 'B0 40 7F', 'контроллер 64 (педаль): 127, канал 1'),
                                   ('18:01:11', 'C0 05', 'инструмент 6, канал 1'))):
        yy = Y + 19 + 22 * k
        FR.text(b, R, 12, X + 10, yy, t, DIM)
        FR.text(b, B, 12, X + 78, yy, m, TXT)
        FR.text(b, R, 12, X + 170, yy, s, TXT)
    TK.scrollbar(b, X + W2 - 15, Y + 1, H2 - 2, 40, 80, True)
    TK.frame(b, X, Y, W2, H2, LINE, cut=False)
    TK.check(b, x + 12, y + 282, 'Слышать на синтезаторе платы', True)
    TK.button(b, x + 12, y + 312, 170, 'Аккорд на синтезатор', 'normal', False)
    TK.button(b, x + 192, y + 312, 170, 'Аккорд в компьютер', 'normal', False)
    TK.button(b, x + w - 12 - 100, y + 312, 100, 'Очистить', 'normal', False)
    OD.status(b, x, y + h - 24, w, 'Принято сообщений: 41 · вход MIDI у этой программы')
    OD.topbar(b, NAME, MENUS)
    return b


PIC = ['................', '..g..g....g..g..', '..g..g....g..g..', '................',
       '.r....r..r....r.', '..r..r....r..r..', '...yy......yy...', '................']


def cell_c():
    b, x, y, w, h = base(2)
    c = {'.': 0, 'r': 1, 'y': 2, 'g': 3}
    p, X, Y = 24, x + 12, y + 8
    TK.rect(b, X, Y, 16 * p + 8, 8 * p + 8, (30, 33, 38))
    im = Image.new('RGB', ((16 * p + 8) * 4, (8 * p + 8) * 4), (30, 33, 38))
    d = ImageDraw.Draw(im)
    for j, l in enumerate(PIC):
        for i, ch in enumerate(l):
            xx, yy = 4 * (4 + i * p + 3), 4 * (4 + j * p + 3)
            d.ellipse((xx, yy, xx + 4 * 18, yy + 4 * 18), fill=LED[c[ch]])
    a = np.asarray(im.resize((16 * p + 8, 8 * p + 8), Image.LANCZOS)).astype(b.dtype)
    b[Y:Y + a.shape[0], X:X + a.shape[1]] = a
    rx = X + 16 * p + 24
    TK.label(b, rx, y + 22, 'Цвет', TXT, B)
    for k, (n, s) in enumerate(((1, 'Красный'), (2, 'Жёлтый'), (3, 'Зелёный'), (0, 'Погасить'))):
        TK.radio(b, rx, y + 34 + 24 * k, '', n == 1)
        TK.rect(b, rx + 24, y + 36 + 24 * k, 12, 12, LED[n])
        TK.label(b, rx + 42, y + 47 + 24 * k, s)
    TK.button(b, rx, y + 148, 120, 'Стереть', 'normal', False)
    TK.button(b, rx, y + 180, 120, 'Залить', 'normal', False)
    TK.label(b, x + 12, y + 238, 'Яркость')
    TK.rect(b, x + 80, y + 232, 220, 4, (200, 205, 214))
    TK.rect(b, x + 80, y + 232, 66, 4, ACC)
    TK.rect(b, x + 141, y + 225, 11, 18, WHITE)
    TK.frame(b, x + 141, y + 225, 11, 18, ACC, cut=False)
    TK.label(b, x + 316, y + 238, '5 из 16')
    TK.label(b, x + 12, y + 274, 'Показать:')
    for k, s in enumerate(('Рожицы', 'Бегущая строка', 'Огонь', 'Все цвета')):
        ww = (90, 130, 90, 100)[k]
        TK.button(b, x + 80 + sum((90, 130, 90, 100)[:k]) + 8 * k, y + 256, ww, s, 'normal', False)
    FR.text(b, R, 12, x + 12, y + 322, 'Рисуйте мышью: на матрице видно сразу. Закроете вкладку — вернётся индикатор громкости.', DIM)
    OD.status(b, x, y + h - 24, w, 'Матрица 16×8 · рисует эта программа')
    OD.topbar(b, NAME, MENUS)
    return b


def cell_d():
    b, x, y, w, h = base(3)
    TK.label(b, x + 12, y + 20, 'USB-порт платы как последовательный', TXT, B)
    X, Y, W2, H2 = x + 12, y + 32, w - 24, 200
    TK.rect(b, X, Y, W2, H2, WHITE)
    for k, (c, s) in enumerate(((DIM, 'Порт открыт'), (TXT, 'hello from the PC'), (ACC, 'привет от Мальвины'), (TXT, 'ok'))):
        FR.text(b, R, 12, X + 10, Y + 20 + 20 * k, s, c)
    TK.frame(b, X, Y, W2, H2, LINE, cut=False)
    TK.field(b, x + 12, y + 242, w - 24 - 120, 'ещё строка', 'focus')
    TK.button(b, x + w - 12 - 110, y + 241, 110, 'Отправить', 'normal', False, default=True)
    TK.check(b, x + 12, y + 280, 'Показывать байты (hex)', False)
    TK.button(b, x + w - 12 - 110, y + 275, 110, 'Очистить', 'normal', False)
    FR.text(b, R, 12, x + 12, y + 326, 'Пока вкладка открыта, отладочные сообщения системы в порт не идут.', DIM)
    OD.status(b, x, y + h - 24, w, 'Принято 21 байт · отправлено 35 байт')
    OD.topbar(b, NAME, MENUS)
    return b


def cell_e():
    b = np.asarray(Image.open(os.path.join(HERE, '../../build/sdk/o4/setsnd_s1.png')).convert('RGB')).astype(np.int32).copy()
    X, Y0, Y1 = 250, 318, 400           # the button and the line under it: a row lower
    part = b[Y0:Y1, X:X + 460].copy()
    b[Y0:Y0 + 36, X:X + 460] = part[2, 2]
    b[Y0 + 36:Y1 + 36, X:X + 460] = part
    TK.check(b, 252, 322, 'Играть с MIDI-клавиатуры (пока её не слушает программа)', True)
    return b


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 60, 560, 240, 'Значок', True, ('close',))
    for k, (v, n) in enumerate((('A', 'A: геймпад'), ('B', 'B: LED-матрица'), ('C', 'C: геймпад и галочка'))):
        x = cx + 30 + k * 180
        DS.put(b, dev_icon(v, 48), x + 10, cy + 24)
        DS.put(b, dev_icon(v, 24), x + 76, cy + 36)
        DS.put(b, dev_icon(v, 16), x + 112, cy + 40)
        FR.text(b, R, 12, x, cy + 98, n, TXT)
    for k, kd in enumerate(('term', 'clock')):
        DS.put(b, OD.prog_icon(kd, 48), cx + 40 + k * 100, cy + 140)
    for k, v in enumerate('ABC'):
        DS.put(b, dev_icon(v, 48), cx + 240 + k * 100, cy + 140)
    cx, cy, cw, ch = OD.win(b, 120, 330, 560, 170, '«О системе»: строка «Плата»', False, ('close',))
    for k, (a, s) in enumerate((('Процессор:', 'TG68K (68000), 25 МГц'), ('Плата:', 'Karabas Mini G, ядро 26122101'), ('Память:', '4 МБ SRAM: занято 1,2 МБ'))):
        TK.label(b, cx + 24, cy + 34 + 26 * k, a, DIM)
        TK.label(b, cx + 124, cy + 34 + 26 * k, s, TXT, B if k == 1 else R)
    FR.text(b, R, 12, cx + 24, cy + 124, 'На старом ядре — как сейчас: «Karabas».', DIM)
    return b


def main():
    OD.sheet('О25: «Проверка устройств» (800×600, 1:1; сообщения и номера — для примера)',
             [('A: Геймпады и кнопки — нажатое подсвечено', cell_a()),
              ('B: MIDI — клавиши, принятые сообщения, проверка обоих выходов', cell_b()),
              ('C: LED-матрица — рисование мышью, яркость, готовые картинки', cell_c()),
              ('D: Порт USB — что пришло (чёрное) и что отправлено (синее)', cell_d()),
              ('E: «Настройки» → «Звук»: новая строка «Играть с MIDI-клавиатуры»', cell_e()),
              ('F: значок программы, три варианта; «О системе» — плата и ядро', cell_f())],
             ['Вход MIDI, матрица и порт заняты, только пока открыта их вкладка; уходите с неё — всё возвращается.',
              'Если устройством пользуется другая программа, вкладка так и скажет: «MIDI занят другой программой».',
              'На старом ядре во вкладках написано, что нужно обновить ядро.'],
             'o25-devices.png')



if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == '--icon':   # the chosen one: the program's file icon, committed
        dev_icon(sys.argv[2], 48).save(os.path.join(HERE, '../../sdk/apps/devices/icon.png'))
    else:
        main()
