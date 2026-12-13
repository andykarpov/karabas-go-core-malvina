#!/usr/bin/env python3
"""Н1.6 (proposed): IRC — a program in a window on ui («Чат IRC»): the connection dialog, a channel (the talk, the
nicks, the line to type), a private talk with unread marks, the connection lost. Writes n16-irc.png. Uses n15_net.py's
drawing (o6_desk / o4_toolkit)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import n15_net as N   # noqa: E402

O, TK, FR, DS = N.O, N.TK, N.FR, N.DS
R, B, TXT, ACC, WHITE, OFF, DIM, OK, BAD = N.R, N.B, N.TXT, N.ACC, N.WHITE, N.OFF, N.DIM, N.OK, N.BAD
NICK = [(46, 110, 190), (176, 70, 40), (40, 130, 80), (140, 60, 160), (180, 120, 20), (30, 130, 140)]
SYS = (120, 126, 136)


def nick_col(n):
    return NICK[sum(map(ord, n)) % len(NICK)]


def base(title, rows, sel, unread=()):
    b = O.desk(prog='Чат IRC', menus=('Файл', 'Правка', 'Канал', 'Справка'))
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 20, 40, 760, 500, 'Чат IRC — ' + title, True)
    TK.rect(b, cx, cy, 160, ch, O.SIDE)                         # the talks: the server, channels, private ones
    TK.rect(b, cx + 159, cy, 1, ch, (210, 214, 220))
    for k, (kind, name) in enumerate(rows):
        yy = cy + 8 + k * 24
        if k == sel:
            TK.rect(b, cx + 4, yy, 151, 22, ACC)
        col = WHITE if k == sel else TXT
        mark = {'srv': '⌂', 'chan': '#', 'priv': '@'}[kind]
        FR.text(b, B, 13, cx + 12, yy + 16, mark, col if k == sel else DIM)
        FR.text(b, B if k in unread else R, 13, cx + 30, yy + 16, name, col)
        if k in unread:
            n = str(unread[k])
            w = FR.width(B, 11, n) + 10
            TK.rect(b, cx + 150 - w, yy + 4, w, 15, (214, 90, 40))
            FR.text(b, B, 11, cx + 155 - w, yy + 16, n, WHITE)
    return b, cx, cy, cw, ch


def talk(b, x, y, w, h, lines):
    TK.rect(b, x, y, w, h, WHITE)
    TK.frame(b, x, y, w, h, (214, 218, 224))
    yy = y + 18
    for t, who, text in lines:
        FR.text(b, R, 12, x + 8, yy, t, OFF)
        if who is None:
            FR.text(b, R, 12, x + 50, yy, text, SYS)
        else:
            FR.text(b, B, 12, x + 50, yy, who, nick_col(who))
            FR.text(b, R, 12, x + 58 + FR.width(B, 12, who), yy, text, TXT)
        yy += 18


def nicks(b, x, y, w, h, names):
    TK.rect(b, x, y, w, h, (248, 249, 251))
    TK.frame(b, x, y, w, h, (214, 218, 224))
    FR.text(b, R, 11, x + 8, y + 16, '%d в канале' % len(names), OFF)
    for k, n in enumerate(names):
        FR.text(b, R, 12, x + 8, y + 36 + 18 * k, n, nick_col(n.lstrip('@+')))


def chan_lines():
    return [('14:02', None, '→ вы вошли в #karabas'), ('14:02', None, 'Тема: Karabas Go, Mini, Mini G — ядра, прошивки, Malvina'),
            ('14:03', 'andyk', 'Malvina уже ходит в сеть: ping, wget, telnet'), ('14:03', 'zxbit', 'а IRC?'),
            ('14:04', 'andyk', 'вот он, в окне :)'), ('14:05', None, '→ retro_vlad вошёл'),
            ('14:05', 'retro_vlad', 'привет всем! https://karabas.uk/ — новая прошивка?'),
            ('14:06', 'zxbit', 'да, 26121301'), ('14:07', 'malvina', 'привет из Malvina на Mini G')]


def cell_a():
    b, cx, cy, cw, ch = base('не подключено', [('srv', 'сервер')], 0)
    talk(b, cx + 170, cy + 10, cw - 180, ch - 56, [])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, 'Сообщение', 'disabled', placeholder=True)
    aw, ah = 400, 300
    ax, ay = O.dialog(b, 'Подключение', aw, ah)
    rows = [('Сервер:', 'irc.libera.chat'), ('Порт:', '6697'), ('Ник:', 'malvina'), ('Каналы:', '#karabas #zx')]
    for k, (a, v) in enumerate(rows):
        TK.label(b, ax + 16, ay + 30 + 36 * k, a)
        TK.field(b, ax + 110, ay + 13 + 36 * k, 80 if a == 'Порт:' else aw - 128, v, 'focus' if k == 2 else 'normal')
    TK.check(b, ax + 110, ay + 162, 'TLS (порт 6697; без ZiFi32 — медленно)', True)
    TK.check(b, ax + 110, ay + 186, 'Запомнить', True)
    FR.text(b, R, 12, ax + 16, ay + 226, 'Пароль ника (NickServ) — позже, командой /msg NickServ.', DIM)
    TK.button(b, ax - 1 + aw - 14 - 120, ay - 25 + ah - 40, 120, 'Подключить', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 120 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'Чат IRC', ('Файл', 'Правка', 'Канал', 'Справка'))
    return b


def cell_b():
    b, cx, cy, cw, ch = base('#karabas', [('srv', 'libera.chat'), ('chan', 'karabas'), ('chan', 'zx'), ('priv', 'zxbit')], 1,
                             {2: 3})
    tw = cw - 180 - 130
    talk(b, cx + 170, cy + 10, tw, ch - 56, chan_lines())
    nicks(b, cx + 170 + tw + 8, cy + 10, 122, ch - 56, ['@andyk', '+zxbit', 'malvina', 'retro_vlad', 'speccy48', 'tsconf'])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, 'кто проверял ZiFi32 на Mini G?', 'focus')
    O.topbar(b, 'Чат IRC', ('Файл', 'Правка', 'Канал', 'Справка'))
    return b


def cell_c():
    b, cx, cy, cw, ch = base('zxbit', [('srv', 'libera.chat'), ('chan', 'karabas'), ('chan', 'zx'), ('priv', 'zxbit')], 3,
                             {1: 12, 2: 3})
    talk(b, cx + 170, cy + 10, cw - 180, ch - 56,
         [('14:10', 'zxbit', 'привет, а telnet в Malvina есть?'), ('14:11', 'malvina', 'есть: telnet HOST, выход — Ctrl+] q'),
          ('14:11', 'zxbit', 'отлично, попробую на BBS')])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, '', 'focus')
    O.topbar(b, 'Чат IRC', ('Файл', 'Правка', 'Канал', 'Справка'))
    return b


def cell_d():
    b, cx, cy, cw, ch = base('libera.chat', [('srv', 'libera.chat'), ('chan', 'karabas'), ('chan', 'zx')], 0)
    talk(b, cx + 170, cy + 10, cw - 180, ch - 56,
         [('14:00', None, 'Подключение к irc.libera.chat:6697 (TLS)…'), ('14:01', None, '*** Looking up your hostname...'),
          ('14:01', None, 'Добро пожаловать в Libera.Chat, malvina'), ('14:20', None, '× связь потеряна: модуль не отвечает'),
          ('14:20', None, 'Переподключение через 30 с… (Файл → Подключить сейчас)')])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, '/join #channel, /msg ник текст, /me …', 'normal', placeholder=True)
    O.topbar(b, 'Чат IRC', ('Файл', 'Правка', 'Канал', 'Справка'))
    return b


def icon(path, n=48):
    """the program's icon (apps/irc/icon.png): two talk bubbles, the front one blue with "#" (drawn at 4x, reduced)"""
    from PIL import Image, ImageDraw
    k = 4
    im = Image.new('RGBA', (n * k, n * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    s = n * k / 48.0

    def bubble(x0, y0, x1, y1, tail, fill, edge):
        d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=7 * s, fill=fill, outline=edge, width=int(1.5 * s))
        d.polygon([(p[0] * s, p[1] * s) for p in tail], fill=fill)
    bubble(16, 5, 45, 27, [(37, 26), (41, 34), (31, 26.5)], (232, 236, 242, 255), (150, 160, 176, 255))
    for yy in (12, 17, 22):
        d.line((21 * s, yy * s, (40 - (yy == 22) * 7) * s, yy * s), fill=(150, 160, 176, 255), width=int(2 * s))
    bubble(3, 15, 34, 39, [(9, 38), (6, 46), (16, 38.5)], (56, 78, 136, 255), (38, 54, 100, 255))
    w = int(2.6 * s)
    d.line((14 * s, 21 * s, 12 * s, 34 * s), fill=(255, 255, 255, 255), width=w)
    d.line((22 * s, 21 * s, 20 * s, 34 * s), fill=(255, 255, 255, 255), width=w)
    d.line((9.5 * s, 25 * s, 26 * s, 25 * s), fill=(255, 255, 255, 255), width=w)
    d.line((8.5 * s, 30 * s, 25 * s, 30 * s), fill=(255, 255, 255, 255), width=w)
    im.resize((n, n), Image.LANCZOS).save(path)


def main():
    if '--icon' in sys.argv:
        icon(sys.argv[sys.argv.index('--icon') + 1])
        return
    O.sheet('Н1.6, эскиз: «Чат IRC» — программа в окне (800×600, 1:1)',
            [('A: «Подключение»: сервер, порт, ник, каналы; TLS — своей библиотекой или ZiFi32', cell_a()),
             ('B: канал: разговор (время, ник цветом), список ников справа, строка ввода', cell_b()),
             ('C: личный разговор; непрочитанное — числом в списке слева', cell_c()),
             ('D: вкладка сервера: сообщения сервера, связь потеряна → переподключение', cell_d())],
            ['Слева — разговоры (ui SIDE): сервер, каналы (#), личные (@); жирным и числом — непрочитанное. Enter — отправить.',
             'Команды в строке: /join, /part, /msg, /me, /nick, /quit, /topic; остальное — в канал. Ссылки — пока текстом.',
             'Меню: Файл (Подключить…, Отключить, Закрыть), Правка (копировать / вставить), Канал (Войти…, Выйти, Тема…).',
             'TLS: ZiFi32 даёт только загрузку файлов (не сокет), поэтому TLS — своя (рукопожатие 9–60 с); без TLS — порт 6667.',
             'Ник уже занят — добавляется «_»; PING сервера — PONG сам; история разговора — 500 строк на вкладку.'],
            'n16-irc.png')


if __name__ == '__main__':
    main()
