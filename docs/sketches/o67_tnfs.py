#!/usr/bin/env python3
"""О67 (proposed): «TNFS» — folders of retro machines on the network: a server's folder, a search, a copy to SD2, a server added.
Writes o67-tnfs.png. The names and sizes are of the real servers (2026-12-27)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O   # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402

TK, FR, R, B = O.TK, O.FR, O.R, O.B
TXT, WHITE, OFF, ACC, LINE = O.TXT, O.WHITE, O.OFF, O.ACC, O.LINE
DIM = (96, 104, 116)
NAME, MENUS = 'TNFS', ('Файл', 'Правка', 'Сервер', 'Справка')
SERVERS = [('ZX Spectrum', 'tnfs.markround.com'), ('FujiNet', 'tnfs.fujinet.online'), ('IRATA.ONLINE', 'irata.online'), ('ZX, zapto', 'zx.zapto.org')]
C = [('file', 'C.A.R.S_the_Computer_Animat.tap', '1 КБ', '06.04.2021'), ('file', 'C.D.U.tap', '42 КБ', '06.04.2021'), ('file', 'C.P.U._Destroyer.tap', '47 КБ', '06.04.2021'),
     ('file', 'C5_Challenge.tap', '4 КБ', '06.04.2021'), ('file', 'C5_Clive.tap', '47 КБ', '06.04.2021'), ('file', 'C64_Emulator.tap', '8 КБ', '06.04.2021')]
ROOT = [('dir', n, '', d) for n, d in (('articles', '29.04.2025'), ('demos', '08.04.2021'), ('games', '16.05.2023'), ('images', '29.04.2025'), ('mags', '05.05.2023'),
                                       ('misc', '20.01.2021'), ('utils', '21.05.2021'))]
IMG = [('img', n + '.scr', '7 КБ', '29.04.2025') for n in ('aliens-neoplasma', 'alioth', 'bobby-carrot', 'bytedelight', 'delta-shadow', 'desertkun')]


def base(path, rows, sel, state, find='', focus=True, dot=(40, 130, 80), up=True, srv=0):
    b = O.desk(prog=NAME, menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 20, 40, 760, 500, NAME + ' — ' + SERVERS[srv][0], focus)
    TK.rect(b, cx, cy, 170, ch - 24, O.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch - 24, (210, 214, 220))
    FR.text(b, B, 11, cx + 10, cy + 18, 'СЕРВЕРЫ', (110, 116, 126))
    for k, (n, a) in enumerate(SERVERS):
        yy = cy + 26 + 40 * k
        if k == srv:
            TK.rect(b, cx + 4, yy, 161, 38, ACC)
        TK.label(b, cx + 12, yy + 16, n, WHITE if k == srv else TXT, B)
        FR.text(b, R, 11, cx + 12, yy + 31, a, (210, 220, 236) if k == srv else DIM)
    TK.button(b, cx + 10, cy + ch - 24 - 36, 149, 'Добавить…', 'normal', True)
    x, w = cx + 180, cw - 190
    TK.button(b, x, cy + 8, 62, 'Вверх', 'normal' if up else 'disabled', True)
    TK.rect(b, x + 70, cy + 8, w - 70 - 190, 26, (240, 242, 246))
    TK.label(b, x + 78, cy + 26, path, TXT)
    TK.field(b, x + w - 182, cy + 8, 182, find or 'Найти в этой папке', 'normal', placeholder=not find)
    O.table(b, x, cy + 42, w, ch - 24 - 42 - 46, rows, sel=sel, focus=focus)
    TK.button(b, x, cy + ch - 24 - 36, 150, 'Скопировать на SD2', 'normal' if sel is not None else 'disabled', True, default=True)
    TK.button(b, x + 160, cy + ch - 24 - 36, 90, 'Открыть', 'normal' if sel is not None else 'disabled', True)
    TK.rect(b, cx, cy + ch - 24, cw, 1, (214, 218, 224))
    TK.rect(b, cx + 12, cy + ch - 15, 7, 7, dot)
    FR.text(b, R, 12, cx + 26, cy + ch - 7, state, DIM)
    return b, (cx, cy, cw, ch)


def cell_a():
    b, _ = base('/images', IMG, 1, '38 объектов, выделен 1 (7 КБ)')
    O.topbar(b, NAME, MENUS)
    return b


def cell_b():
    rows = [('file', "Cabman.tap", '10 КБ', '06.04.2021'),
            ('file', "Capman.tap", '6 КБ', '06.04.2021'),
            ('file', "Carmania.tap", '16 КБ', '06.04.2021'),
            ('file', "Carrier_Command.tap", '67 КБ', '24.12.1996'),
            ('file', "Catchman.tap", '13 КБ', '06.04.2021'),
            ('file', "Caveman.tap", '7 КБ', '29.12.1994'),
            ('file', "Caveman_Gus.tap", '7 КБ', '06.04.2021'),
            ('file', "Cavemania.tap", '47 КБ', '22.05.1999'),
            ('file', "Che-Man.tap", '21 КБ', '06.04.2021'),
            ('file', "Chockman.tap", '18 КБ', '05.12.1999'),
            ('file', "Chocman.tap", '18 КБ', '06.04.2021'),
            ('file', "Chuckman.tap", '23 КБ', '06.10.1993'),
            ('file', "Class_50_Fleet_Manager.tap", '35 КБ', '06.04.2021'),
            ('file', "Clickmania.tap", '160 КБ', '06.04.2021'),
            ('file', "ClimbingMan.tap", '17 КБ', '06.04.2021'),
            ('file', "Clock_Man.tap", '2 КБ', '06.04.2021'),
            ('file', "Comando_Quatro.tap", '48 КБ', '31.07.1996')]
    b, _ = base('/games/c', rows, 1, 'Найдено: 25 в /games/c (в самой папке 880)', find='man')
    O.topbar(b, NAME, MENUS)
    return b


def cell_c():
    b, (cx, cy, cw, ch) = base('/games/c', C, 2, 'Копируется с tnfs.markround.com', focus=False, dot=(180, 120, 20))
    aw, ah = 400, 176
    ax, ay = O.dialog(b, 'Копирование', aw, ah)
    TK.label(b, ax + 16, ay + 26, 'C.P.U._Destroyer.tap', TXT, B)
    FR.text(b, R, 12, ax + 16, ay + 46, 'в /sd2/malvina/TNFS/tnfs.markround.com/games/c', DIM)
    O.progress(b, ax + 16, ay + 60, aw - 34, 0.62)
    FR.text(b, R, 12, ax + 16, ay + 94, '29 КБ из 47 · 2,5 КБ/с · осталось около 7 с', DIM)
    TK.button(b, ax - 1 + aw - 14 - 100, ay - 25 + ah - 40, 100, 'Остановить', 'normal', True)
    O.topbar(b, NAME, MENUS)
    return b


def cell_d():
    b, _ = base('/', ROOT, 2, '39 объектов', focus=False, up=False)
    aw, ah = 400, 206
    ax, ay = O.dialog(b, 'Новый сервер', aw, ah)
    for k, (lab, v, st) in enumerate((('Адрес:', '192.168.1.20', 'focus'), ('Название:', 'Домашний', 'normal'))):
        TK.label(b, ax + 16, ay + 30 + 36 * k, lab)
        TK.field(b, ax + 96, ay + 13 + 36 * k, aw - 114, v, st)
    FR.text(b, R, 12, ax + 16, ay + 104, 'Подойдёт и свой: программа tnfsd на ПК раздаёт папку.', DIM)
    FR.text(b, R, 12, ax + 16, ay + 124, 'Связь не шифруется: не для личных файлов.', DIM)
    TK.button(b, ax - 1 + aw - 14 - 110, ay - 25 + ah - 40, 110, 'Добавить', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 110 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, NAME, MENUS)
    return b


def icon(n=48):
    """a tape cassette, an arrow down over it: a file taken from the network (drawn at 8x, reduced)"""
    s = 8
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    q = lambda *a: tuple(v * s for v in a)
    d.rounded_rectangle(q(3, 13, 45, 43), 3 * s, fill=(62, 70, 84), outline=(30, 34, 42), width=s + s // 2)
    d.rounded_rectangle(q(8, 17, 40, 34), 2 * s, fill=(240, 240, 234))
    for k, c in enumerate(((206, 52, 44), (232, 190, 40), (58, 150, 84), (52, 120, 200))):
        d.rectangle(q(8, 29 + 1.25 * k, 40, 30.25 + 1.25 * k), fill=c)
    for x in (16, 32):
        d.ellipse(q(x - 4, 20, x + 4, 28), fill=(62, 70, 84))
        d.ellipse(q(x - 1.6, 22.4, x + 1.6, 25.6), fill=(240, 240, 234))
    d.polygon(q(14, 43, 17, 37, 31, 37, 34, 43), fill=(98, 108, 126))
    d.polygon(q(20, 2, 28, 2, 28, 10, 34, 10, 24, 20, 14, 10, 20, 10), fill=(57, 100, 176), outline=(255, 255, 255), width=s)
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    O.sheet('О67, эскиз: «TNFS» — сетевые архивы для ретромашин (800×600, 1:1)',
            [('A: сервер слева, его папка справа; «Открыть» показывает текст и экран .scr', cell_a()),
             ('B: поиск в папке делает сам сервер', cell_b()),
             ('C: копирование на SD2, в папку с тем же путём; можно остановить', cell_c()),
             ('D: свой сервер; список хранится в настройках', cell_d())],
            ['Четыре сервера слева — уже в списке, все отвечали 2026-12-27. Имена и размеры файлов настоящие.',
             'Скорость задаёт сеть: 512 байт за один ответ, то есть 2–4 КБ/с. Лента ZX на 48 КБ — от 12 до 25 секунд.',
             'Работает через ESP8266 (нужен UDP); через один ZiFi32 — нет, программа так и скажет.'],
            'o67-tnfs.png')
