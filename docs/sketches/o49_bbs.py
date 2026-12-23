#!/usr/bin/env python3
"""О49 (proposed): «BBS», a telnet terminal for bulletin boards: ANSI 80 x 25, files by ZMODEM, RIPscrip. Writes o49-bbs.png.
The screens shown are made up here, not any BBS's own. Fonts: o49-fonts.json (its "from" says whose)."""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import n16_irc as I   # noqa: E402

O, TK, FR = I.O, I.TK, I.FR
F = json.load(open(os.path.join(HERE, 'o49-fonts.json')))
MENUS = ('Файл', 'Правка', 'Вид', 'Связь', 'Справка')
EGA = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0), (170, 0, 170), (170, 85, 0), (170, 170, 170),
       (85, 85, 85), (85, 85, 255), (85, 255, 85), (85, 255, 255), (255, 85, 85), (255, 85, 255), (255, 255, 85), (255, 255, 255)]


def put(b, a, x, y):
    b[y:y + a.shape[0], x:x + a.shape[1]] = a


def bits(ch, font='vga16'):
    if ch in '█▀▄▌▐▓':                               # not in the package's fonts: drawn, as the program will
        a = np.zeros((16, 8), bool)
        if ch == '▓':
            a[:] = [[(x + 2 * y) % 4 != 0 for x in range(8)] for y in range(16)]
        else:
            a[{'▀': slice(0, 8), '▄': slice(8, 16)}.get(ch, slice(0, 16)), {'▌': slice(0, 4), '▐': slice(4, 8)}.get(ch, slice(0, 8))] = True
        return a
    g = bytes.fromhex(F[font].get(ch) or F[font]['?'])
    return np.array([[v >> (7 - c) & 1 for c in range(8)] for v in g], bool)


class Text:
    """80 x 25 characters, PC colours"""
    def __init__(self, font='vga16'):
        self.c = [[(' ', 7, 0)] * 80 for _ in range(25)]
        self.font = font

    def t(self, r, c, s, fg=7, bg=0):
        for k, ch in enumerate(s):
            if 0 <= c + k < 80:
                self.c[r][c + k] = (ch, fg, bg)

    def arr(self, cur=None):
        h = 16
        a = np.zeros((25 * h, 640, 3), np.int32)
        for r in range(25):
            for c in range(80):
                ch, fg, bg = self.c[r][c]
                a[r * h:r * h + h, c * 8:c * 8 + 8] = np.where(bits(ch, self.font)[..., None], EGA[fg], EGA[bg])
        if cur:
            a[cur[0] * h + 13:cur[0] * h + 15, cur[1] * 8:cur[1] * 8 + 8] = EGA[7]
        return a


def banner(s, r0, c0, word, cols):
    """big letters of half blocks, from the font's own bits"""
    for k, ch in enumerate(word):
        g = bits(ch)[1:13]
        for r in range(6):
            for c in range(8):
                u, d = g[r * 2, c], g[r * 2 + 1, c]
                if u or d:
                    s.t(r0 + r, c0 + k * 8 + c, '█' if u and d else '▀' if u else '▄', cols[r])


def welcome(font='vga16'):
    s = Text(font)
    s.t(0, 0, '░▒▓' + '█' * 74 + '▓▒░', 1)
    s.t(0, 26, ' Welcome aboard, traveller! ', 15, 1)
    banner(s, 2, 12, 'MALVINA', [15, 11, 11, 3, 9, 1])
    s.t(9, 23, '-= node 1 of 4 =- since 2026 -=-', 8)
    s.t(11, 8, '╔' + '═' * 30 + '╗', 3)
    s.t(11, 42, '╔' + '═' * 30 + '╗', 3)
    left = [('M', 'Message areas'), ('F', 'File areas'), ('D', 'Door games'), ('C', 'Chat with sysop'), ('G', 'Goodbye')]
    for k in range(7):
        for c in (8, 42):
            s.t(12 + k, c, '║', 3)
            s.t(12 + k, c + 31, '║', 3)
        if 1 <= k <= 5:
            key, name = left[k - 1]
            s.t(12 + k, 12, '[', 8)
            s.t(12 + k, 13, key, 14)
            s.t(12 + k, 14, ']', 8)
            s.t(12 + k, 17, name, 15 if k == 1 else 7)
    s.t(19, 8, '╚' + '═' * 30 + '╝', 3)
    s.t(19, 42, '╚' + '═' * 30 + '╝', 3)
    for k, (a, v) in enumerate((('Callers', '1 042'), ('Messages', '318'), ('Files', '96'), ('New for you', '7'))):
        s.t(13 + k, 46, a, 7)
        s.t(13 + k, 60, v, 10)
    s.t(17, 46, '█' * 14 + '▒' * 10, 2)
    s.t(17, 71 - 1, ' ', 2)
    s.t(22, 8, 'Command', 11)
    s.t(22, 16, '(? = help)', 8)
    s.t(22, 27, ':', 15)
    return s


def russian():
    s = Text()
    s.t(1, 4, '┌' + '─' * 70 + '┐', 6)
    for r in range(2, 5):
        s.t(r, 4, '│' + ' ' * 70 + '│', 6)
    s.t(3, 25, 'Станция «Малина», узел 1', 14)
    s.t(5, 4, '└' + '─' * 70 + '┘', 6)
    for k, (a, v) in enumerate((('Время работы', 'круглосуточно'), ('Кодировка', 'CP866 (альтернативная)'), ('Тематика', 'ретрокомпьютеры'))):
        s.t(7 + k, 6, a, 3)
        s.t(7 + k, 20, ': ' + v, 7)
    s.t(11, 6, '1', 14)
    s.t(11, 9, 'Почта и эхоконференции')
    s.t(12, 6, '2', 14)
    s.t(12, 9, 'Файлы')
    s.t(13, 6, '3', 14)
    s.t(13, 9, 'Игры')
    s.t(14, 6, '0', 14)
    s.t(14, 9, 'Выход')
    s.t(17, 6, 'Ваш выбор:', 15)
    return s


def session(b, a, title, state, info, h=400):
    """the window: the screen dot for dot, the line under it"""
    w = 640
    cx, cy, _, _ = O.win(b, 60, 44, w + 2, 25 + h + 26 + 1, 'BBS — ' + title, True, buttons=('min', 'close'))
    put(b, a, cx, cy)
    TK.rect(b, cx, cy + h, w, 1, (200, 204, 212))
    FR.text(b, I.R, 11, cx + 8, cy + h + 18, state, I.OK)
    FR.text(b, I.R, 11, cx + w - 8 - FR.width(I.R, 11, info), cy + h + 18, info, I.DIM)
    return cx, cy


def desk():
    b = O.desk(prog='BBS', menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['term'])
    return b


BOOK = [('Level 29', 'bbs.fozztexx.com:23', 'RetroBattlestations; гость: VISITOR', ()),
        ('Vertrauen', 'vert.synchro.net:23', 'Домашняя BBS программы Synchronet; гость: Guest', ()),
        ('Lost Chord', 'tlcbbs.synchro.net:6023', 'Searchlight BBS, векторная графика', ('RIP',)),
        ('Black Flag', 'blackflag.acid.org:23', 'ANSI-графика группы ACiD', ()),
        ('20 For Beers', '20forbeers.com:1337', 'Для старых машин и новых терминалов', ()),
        ('OldChat', 'bbs.oldchat.ru:23', 'По-русски', ('CP866',)),
        ('Hobbit Station', 'wfido.ru:1234', 'По-русски; работает на Pentagon 512', ('CP866',))]


def cell_book():
    b = desk()
    cx, cy, cw, ch = O.win(b, 110, 56, 580, 460, 'BBS', True, buttons=('min', 'close'))
    FR.text(b, I.R, 13, cx + 16, cy + 26, 'Куда позвонить:', I.TXT)
    TK.rect(b, cx + 16, cy + 40, cw - 32, ch - 124, I.WHITE)
    TK.frame(b, cx + 16, cy + 40, cw - 32, ch - 124, (170, 176, 186))
    for k, (n, host, what, tags) in enumerate(BOOK):
        yy = cy + 42 + 40 * k
        if k == 0:
            TK.rect(b, cx + 18, yy, cw - 36, 38, I.ACC)
        c1, c2 = (I.WHITE, (214, 222, 238)) if k == 0 else (I.TXT, I.DIM)
        FR.text(b, I.B, 13, cx + 28, yy + 16, n, c1)
        FR.text(b, I.R, 11, cx + 28, yy + 31, what, c2)
        FR.text(b, I.R, 11, cx + cw - 30 - FR.width(I.R, 11, host), yy + 16, host, c2)
        x = cx + cw - 30
        for t in tags:
            w = FR.width(I.B, 10, t) + 10
            x -= w
            TK.frame(b, x, yy + 21, w, 14, (90, 120, 170))
            FR.text(b, I.B, 10, x + 5, yy + 32, t, (60, 90, 150))
            x -= 4
    FR.text(b, I.R, 11, cx + 16, cy + ch - 62, 'Нужен модуль ESP8266. Имя и пароль спрашивает сама BBS. Связь не шифруется.', I.DIM)
    TK.button(b, cx + 16, cy + ch - 40, 110, 'Добавить…', 'normal', True)
    TK.button(b, cx + 134, cy + ch - 40, 110, 'Изменить…', 'normal', True)
    TK.button(b, cx + cw - 136, cy + ch - 40, 120, 'Подключить', 'normal', True, default=True)
    O.topbar(b, 'BBS', MENUS)
    return b


def cell_ansi():
    b = desk()
    session(b, welcome().arr((22, 29)), 'пример', '● на связи 00:03:10', 'ANSI 80×25    CP437    F11 — во весь экран')
    O.topbar(b, 'BBS', MENUS)
    return b


def cell_view():
    b = desk()
    session(b, russian().arr((17, 17)), 'пример', '● на связи 00:00:42', 'ANSI 80×25    CP866    F11 — во весь экран')
    mx = O.topbar(b, 'BBS', MENUS, open_menu='Вид')
    O.menu(b, mx, 24, [('Во весь экран', 'F11', 'normal'), None, ('Кодировка: CP437', '', 'normal'), ('Кодировка: CP866', '', 'checked'),
                       ('Кодировка: KOI8-R', '', 'normal'), ('Кодировка: UTF-8', '', 'normal'), None, ('Мигание', '', 'checked'),
                       ('Показать прокрученное', 'Shift+PgUp', 'normal')], w=290)
    return b


def cell_edit():
    b = desk()
    session(b, np.zeros((400, 640, 3), np.int32), 'не подключено', '', 'ANSI 80×25')
    aw, ah = 420, 270
    ax, ay = O.dialog(b, 'Новая BBS', aw, ah)
    for k, (a, v) in enumerate((('Название:', 'Моя BBS'), ('Адрес:', 'bbs.example.org'), ('Порт:', '23'), ('Кодировка:', 'CP437 (латиница, графика)'))):
        TK.label(b, ax + 16, ay + 30 + 36 * k, a)
        TK.field(b, ax + 110, ay + 13 + 36 * k, 80 if a == 'Порт:' else aw - 128, v, 'focus' if k == 1 else 'normal')
    FR.put(b, TK.mark('down', I.TXT), ax + aw - 38, ay + 13 + 36 * 3 + 4)
    TK.check(b, ax + 110, ay + 162, 'Графика RIP, если BBS умеет', True)
    TK.button(b, ax - 1 + aw - 14 - 120, ay - 25 + ah - 40, 120, 'Сохранить', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 230, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'BBS', MENUS)
    return b


def cell_zm():
    b = desk()
    s = welcome()
    s.t(22, 27, ': F', 15)
    s.t(23, 8, 'Sending MALVINA.ZIP, ZMODEM...', 7)
    session(b, s.arr(), 'пример', '● на связи 00:05:27', 'ANSI 80×25    CP437    ZMODEM')
    aw, ah = 420, 180
    ax, ay = O.dialog(b, 'Приём файла', aw, ah)
    FR.text(b, I.B, 13, ax + 16, ay + 28, 'MALVINA.ZIP', I.TXT)
    FR.text(b, I.R, 11, ax + 16, ay + 46, 'на SD2, в папку Downloads', I.DIM)
    TK.rect(b, ax + 16, ay + 60, aw - 34, 14, (228, 231, 236))
    TK.rect(b, ax + 16, ay + 60, int((aw - 34) * 0.62), 14, I.ACC)
    FR.text(b, I.R, 12, ax + 16, ay + 94, '238 из 384 КБ', I.TXT)
    t = 'осталось 0:19'
    FR.text(b, I.R, 12, ax + aw - 18 - FR.width(I.R, 12, t), ay + 94, t, I.TXT)
    TK.button(b, ax - 1 + aw - 14 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'BBS', MENUS)
    return b


def rip():
    im = Image.new('RGB', (640, 350), EGA[1])
    d = ImageDraw.Draw(im)
    d.fontmode = '1'
    fd = '/usr/share/fonts/truetype/dejavu/'
    big = ImageFont.truetype(fd + 'DejaVuSerif-Bold.ttf', 40)
    mid = ImageFont.truetype(fd + 'DejaVuSans-Bold.ttf', 14)
    for y in range(0, 200):                          # the sky: EGA dither
        for x in range((y % 2), 640, 2 + (199 - y) // 25):
            im.putpixel((x, y), EGA[9 if y < 130 else 13])
    d.ellipse((470, 60, 570, 160), fill=EGA[14], outline=EGA[15])
    for y in range(112, 160, 8):
        d.rectangle((465, y, 575, y + 2), fill=EGA[5])
    d.polygon([(0, 200), (90, 110), (150, 160), (240, 80), (350, 200)], fill=EGA[3], outline=EGA[11])
    d.polygon([(240, 80), (270, 113), (244, 124), (222, 98)], fill=EGA[15])
    d.polygon([(280, 200), (400, 130), (470, 172), (540, 140), (640, 200)], fill=EGA[2], outline=EGA[10])
    d.rectangle((0, 200, 640, 350), fill=EGA[8])
    for k in range(-14, 15):
        d.line((320 + k * 16, 200, 320 + k * 90, 350), fill=EGA[5])
    for y in (206, 214, 226, 242, 264, 294, 332):
        d.line((0, y, 640, y), fill=EGA[5])
    d.text((27, 19), 'Malvina BBS', font=big, fill=EGA[0])
    d.text((24, 16), 'Malvina BBS', font=big, fill=EGA[14])

    def button(x, y, w, s, down=False):
        d.rectangle((x, y, x + w, y + 34), fill=EGA[7], outline=EGA[0])
        a, z = (EGA[8], EGA[15]) if down else (EGA[15], EGA[8])
        for k in (1, 2):
            d.line((x + k, y + 34 - k, x + k, y + k, x + w - k, y + k), fill=a)
            d.line((x + k, y + 34 - k, x + w - k, y + 34 - k, x + w - k, y + k), fill=z)
        tw = d.textlength(s, font=mid)
        o = 1 if down else 0
        d.text((x + (w - tw) // 2 + o, y + 9 + o), s, font=mid, fill=EGA[1])
    for k, s in enumerate(('Messages', 'Files', 'Games', 'Chat')):
        button(30 + 150 * k, 226, 130, s, k == 1)
    button(480, 292, 130, 'Goodbye')
    d.rectangle((30, 292, 460, 326), fill=EGA[0], outline=EGA[15])
    a = np.asarray(im).astype(np.int32).copy()
    for k, ch in enumerate('Click a button or press its first letter'):
        m = bits(ch, 'vga14')
        x, y = 40 + 8 * k, 302
        a[y:y + 14, x:x + 8][m] = EGA[10]
    return a


def cell_rip():
    b = desk()
    session(b, rip(), 'пример', '● на связи 00:01:15', 'RIP 640×350    щелчок по кнопке — ответ BBS', h=350)
    O.topbar(b, 'BBS', MENUS)
    return b


def strip():
    """the two fonts, 2 x"""
    s = np.full((196, 2 * O.W + 10, 3), 255, np.int32)
    for k, (f, cap) in enumerate((('vga16', 'Шрифт 1: VGA (u_vga16, лицензия MIT) — как на экране ПК'), ('terminus16', 'Шрифт 2: Terminus (OFL) — тоньше и ровнее'))):
        x = k * (O.W + 10)
        FR.text(s, I.R, 13, x, 16, cap, I.TXT)
        t = Text(f)
        t.t(0, 1, '╔═══════════════════════════════════════╗', 11)
        t.t(1, 1, '║ Message areas  0123456789  ░▒▓█▀▄▌▐ ║', 14)
        t.t(1, 1, '║', 11)
        t.t(1, 41, '║', 11)
        t.t(1, 40, ' ', 11)
        t.t(2, 1, '║ Почта, файлы, игры: Съешь ещё булок  ', 15)
        t.t(2, 1, '║', 11)
        t.t(2, 41, '║', 11)
        t.t(3, 1, '╚═══════════════════════════════════════╝', 11)
        a = t.arr()[:80, :352]
        put(s, np.repeat(np.repeat(a, 2, 0), 2, 1)[:, :800], x, 26)
    return s


def main():
    O.sheet('О49, эскиз: «BBS» — терминал для досок объявлений (800×600, 1:1); экраны BBS придуманы для эскиза',
            [('A. Список BBS при запуске; метки: графика RIP, русская кодировка', cell_book()),
             ('B. На связи: 80×25, точка в точку (640×400)', cell_ansi()),
             ('C. Меню «Вид»: кодировка запоминается для каждой BBS', cell_view()),
             ('D. «Добавить…» и «Изменить…»; галочка RIP — с третьего выпуска', cell_edit()),
             ('E. Второй выпуск: приём файлов по ZMODEM начинается сам', cell_zm()),
             ('F. Третий выпуск: графика RIP 640×350, кнопки нажимаются мышью', cell_rip())],
            ['Меню и клавиши: почти все Ctrl + буква нужны самой BBS, поэтому «Копировать» — Ctrl+Ins, «Вставить» — Shift+Ins, список BBS — Alt+D, отбой — Alt+H.',
             'Меню «Связь»: список BBS, позвонить ещё раз, повесить трубку; со второго выпуска — «Отправить файл…».',
             'Во весь экран — та же картинка точка в точку посередине чёрного экрана, без растягивания.',
             'Меню «Программы» → «Интернет»; отдельная программа в «Каталоге».'],
            'o49-bbs.png', strip())


if __name__ == '__main__':
    main()
