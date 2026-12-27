#!/usr/bin/env python3
"""О64 (proposed): «Меш-чат» — a Meshtastic client on /dev/usb (a LoRa node on the board's USB): no node, a channel,
a private talk with the state of delivery, the list of nodes. Writes o64-mesh.png. Uses n16_irc.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import n16_irc as I   # noqa: E402

O, TK, FR = I.O, I.TK, I.FR
R, B, TXT, ACC, WHITE, OFF, DIM, SYS = I.R, I.B, I.TXT, I.ACC, I.WHITE, I.OFF, I.DIM, I.SYS
MENUS = ('Файл', 'Правка', 'Разговор', 'Справка')
NAME = 'Меш-чат'
GOOD, WARN, BAD = (40, 130, 80), (180, 120, 20), (180, 52, 44)
ROWS = [('nodes', 'Узлы'), ('chan', 'LongFast'), ('chan', 'karabas'), ('priv', 'Дача'), ('priv', 'Рюкзак')]
ST = 24                                                     # the status line


def base(title, rows, sel, status, unread=()):
    b = O.desk(prog=NAME, menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 20, 40, 760, 500, NAME + ' — ' + title, True)
    TK.rect(b, cx, cy, 160, ch - ST, O.SIDE)
    TK.rect(b, cx + 159, cy, 1, ch - ST, (210, 214, 220))
    for k, (kind, name) in enumerate(rows):
        yy = cy + 8 + k * 24
        if k == sel:
            TK.rect(b, cx + 4, yy, 151, 22, ACC)
        col = WHITE if k == sel else TXT
        x = cx + 12
        if kind == 'nodes':                                 # three joined dots
            c = col if k == sel else DIM
            for dx, dy in ((0, 12), (8, 12), (4, 5)):
                TK.rect(b, x + dx, yy + dy, 4, 4, c)
        else:
            FR.text(b, B, 13, x, yy + 16, '#' if kind == 'chan' else '@', col if k == sel else DIM)
        FR.text(b, B if k in unread else R, 13, cx + 30, yy + 16, name, col)
        if k in unread:
            n = str(unread[k])
            w = FR.width(B, 11, n) + 10
            TK.rect(b, cx + 150 - w, yy + 4, w, 15, (214, 90, 40))
            FR.text(b, B, 11, cx + 155 - w, yy + 16, n, WHITE)
    TK.rect(b, cx, cy + ch - ST, cw, 1, (210, 214, 220))
    dot, text, right = status
    TK.rect(b, cx + 12, cy + ch - 15, 7, 7, dot)
    FR.text(b, R, 12, cx + 26, cy + ch - 7, text, DIM)
    FR.text(b, R, 12, cx + cw - 12 - FR.width(R, 12, right), cy + ch - 7, right, DIM)
    return b, cx, cy, cw, ch - ST


def talk(b, x, y, w, h, lines):
    """(time, who, text, the note at the right, its colour)"""
    I.talk(b, x, y, w, h, [l[:3] for l in lines])
    for k, l in enumerate(lines):
        if len(l) > 3:
            FR.text(b, R, 11, x + w - 10 - FR.width(R, 11, l[3]), y + 18 + 18 * k, l[3], l[4] if len(l) > 4 else OFF)


def field(b, cx, cy, cw, ch, text, state, count, ph=False):
    TK.field(b, cx + 170, cy + ch - 34, cw - 180 - 62, text, state, placeholder=ph)
    FR.text(b, R, 11, cx + cw - 10 - FR.width(R, 11, count), cy + ch - 18, count, OFF)


UP = (GOOD, 'Малина (MLVN), Heltec V3, EU_868, LongFast', 'узлов: 6, на связи: 4')


def cell_a():
    b, cx, cy, cw, ch = base('нет узла', ROWS[:1], 0, (BAD, 'Узел не отвечает', 'проверка каждые 5 с'))
    x, y = cx + 170, cy + 10
    TK.rect(b, x, y, cw - 180, ch - 20, WHITE)
    TK.frame(b, x, y, cw - 180, ch - 20, (214, 218, 224))
    FR.text(b, B, 15, x + 40, y + 90, 'Подключите узел Meshtastic к USB платы', TXT)
    for k, s in enumerate(['1.  Наденьте антенну: без неё передатчик узла может сгореть.',
                           '2.  Вставьте узел в разъём для клавиатуры и мыши или в USB-хаб.',
                           '3.  Регион (EU_868 и другие) один раз задаётся с телефона или ПК.']):
        FR.text(b, R, 13, x + 40, y + 124 + 24 * k, s, TXT)
    FR.text(b, R, 12, x + 40, y + 210, 'Другой USB-UART адаптер в это время должен быть отключён.', DIM)
    TK.button(b, x + 40, y + 232, 150, 'Проверить сейчас', 'normal', True, default=True)
    O.topbar(b, NAME, MENUS)
    return b


def cell_b():
    b, cx, cy, cw, ch = base('#LongFast', ROWS, 1, UP, {2: 3})
    talk(b, cx + 170, cy + 10, cw - 180, ch - 54,
         [('14:01', None, 'Узел на связи: настройки приняты, узлов 6'),
          ('14:03', 'Дача', 'всем привет, кто слышит?', '2 хопа, SNR 6.5'),
          ('14:03', 'Крыша', 'слышу отлично', 'напрямую, SNR 11.0'),
          ('14:04', 'Малина', 'привет из Malvina OS', 'передано в эфир', GOOD),
          ('14:06', 'Рюкзак', 'я на холме, батарея 71 %', '3 хопа, SNR -4.2'),
          ('14:07', '!a1b2c3d4', 'тест', '1 хоп, SNR 2.0')])
    field(b, cx, cy, cw, ch, 'кто на 868 в центре?', 'focus', '32 / 200')
    O.topbar(b, NAME, MENUS)
    return b


def cell_c():
    b, cx, cy, cw, ch = base('Дача', ROWS, 3, UP, {2: 5})
    talk(b, cx + 170, cy + 10, cw - 180, ch - 54,
         [('14:10', 'Дача', 'полил помидоры?', '2 хопа, SNR 6.0'),
          ('14:11', 'Малина', 'да, утром', 'доставлено', GOOD),
          ('14:15', 'Малина', 'насос выключил', 'не доставлено: нет ответа', BAD),
          ('14:16', 'Малина', 'насос выключил', 'отправка…', WARN)])
    field(b, cx, cy, cw, ch, '', 'focus', '0 / 200')
    O.topbar(b, NAME, MENUS)
    return b


def cell_d():
    b, cx, cy, cw, ch = base('узлы', ROWS, 0, UP, {2: 5})
    x, y, w, h = cx + 170, cy + 10, cw - 180, ch - 54
    TK.rect(b, x, y, w, h, WHITE)
    TK.frame(b, x, y, w, h, (214, 218, 224))
    cols = [(10, 'Имя'), (140, 'Коротко'), (216, 'Слышали'), (320, 'Хопы'), (394, 'SNR'), (454, 'Батарея')]
    TK.rect(b, x + 1, y + 1, w - 2, 23, (240, 242, 246))
    for dx, t in cols:
        FR.text(b, B, 12, x + dx, y + 17, t, DIM)
    rows = [('Малина (это вы)', 'MLVN', 'сейчас', '', '', 'от USB'), ('Крыша', 'KRSH', '1 мин назад', '0', '11.0', '98 %'),
            ('Дача', 'DACH', '4 мин назад', '2', '6.0', '84 %'), ('Рюкзак', 'RKZK', '12 мин назад', '3', '-4.2', '71 %'),
            ('!a1b2c3d4', 'c3d4', '20 мин назад', '1', '2.0', ''), ('Маяк', 'MAYK', 'вчера', '4', '-9.5', '')]
    for k, r in enumerate(rows):
        yy = y + 24 + 22 * k
        if k == 2:
            TK.rect(b, x + 1, yy, w - 2, 22, ACC)
        for (dx, _), t in zip(cols, r):
            FR.text(b, R, 12, x + dx, yy + 15, t, WHITE if k == 2 else OFF if k == 5 else TXT)
    TK.button(b, cx + 170, cy + ch - 36, 110, 'Написать', 'normal', True, default=True)
    FR.text(b, R, 12, cx + 294, cy + ch - 18, 'Двойной щелчок по узлу — личный разговор', DIM)
    O.topbar(b, NAME, MENUS)
    return b


def icon(n=48):
    """a bubble of talk with the three joined dots of the nodes (drawn at 8x, reduced)"""
    from PIL import Image, ImageDraw
    s = 8
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    q = lambda *a: tuple(v * s for v in a)
    edge, blue = (38, 60, 104), (62, 98, 158)
    d.polygon(q(10, 32, 9, 45, 24, 34), fill=edge)
    d.rounded_rectangle(q(3, 5, 45, 37), 8 * s, fill=edge)
    d.polygon(q(12, 33, 11.5, 41.5, 21, 34), fill=blue)
    d.rounded_rectangle(q(4.5, 6.5, 43.5, 35.5), 6.5 * s, fill=blue)
    p = ((13.5, 27), (24, 13.5), (34.5, 27))
    for a, b in ((0, 1), (1, 2), (0, 2)):
        d.line(q(*p[a], *p[b]), fill=(188, 206, 236), width=2 * s)
    for (x, y), c in zip(p, ((255, 255, 255), (240, 150, 50), (255, 255, 255))):
        d.ellipse(q(x - 4.5, y - 4.5, x + 4.5, y + 4.5), fill=c)
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    O.sheet('О64, эскиз: «Меш-чат» — клиент Meshtastic, узел LoRa в USB платы (800×600, 1:1)',
            [('A: узла нет или он молчит', cell_a()),
             ('B: канал; справа хопы и SNR, у своих сообщений — состояние', cell_b()),
             ('C: личный разговор: отправка, доставлено, не доставлено', cell_c()),
             ('D: список узлов, отсюда начинают личный разговор', cell_d())],
            ['Слева — узлы, каналы (#), личные разговоры (@); число — непрочитанное. Внизу — узел, регион, сколько узлов слышно.',
             'Счётчик у строки ввода — в байтах, предел 200: кириллица занимает 2 байта, то есть около 100 русских букв.',
             'В канале «передано в эфир» не значит «прочитано»; «доставлено» бывает только в личном разговоре.',
             'Настройки узла (регион, каналы, ключи) программа в первой версии только читает.',
             'Имена и сообщения на эскизе выдуманы.'],
            'o64-mesh.png')
