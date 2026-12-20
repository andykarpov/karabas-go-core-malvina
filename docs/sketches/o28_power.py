#!/usr/bin/env python3
"""О28 sketches for approval: switching off and restarting, the safe mode:
    python3 docs/sketches/o28_power.py  ->  docs/sketches/o28-power.png, o28-safe.png
The look, the wallpaper and the dark theme are those of o27_look.py, the boot screen is the system's (sdk/os/pics/Boot.mvp)."""
import os
import numpy as np
from PIL import Image
import o27_look as L

OD, FR, DK, TK, A26 = L.OD, L.FR, L.DK, L.TK, L.A26
R, B, W, H, TXT, DIM, WHITE = L.R, L.B, L.W, L.H, L.TXT, L.DIM, L.WHITE
ORANGE, RED, BLUE = (230, 160, 40), (220, 60, 50), L.ACC
SYS = [('О Malvina', '', 'normal'), None, ('Программы', '>', 'normal'), ('Все программы…', '', 'normal'), None, ('Файлы', '', 'normal'),
       ('Настройки…', '', 'normal'), None]
SYS_EN = [('About Malvina', '', 'normal'), None, ('Programs', '>', 'normal'), ('All programs…', '', 'normal'), None, ('Files', '', 'normal'),
          ('Settings…', '', 'normal'), None]


def width(s, f=R):
    return FR.width(f, L.S.px, s)


def sign(b, x, y, mark, col):
    FR.put(b, L._mark('disc', col, 16).resize((28, 28), Image.LANCZOS), x, y)
    L._text(b, B, 16, x + 14 - FR.width(B, 16, mark) // 2, y + 20, mark, WHITE)


def box(b, y, w, title, lines, buttons, mark='!', col=ORANGE, check=None, left=None, x=None):
    """a window of the system in the middle: the mark, the lines (the first bold), the buttons from the right, the last the default"""
    h = 24 + 26 + 18 * len(lines) + (30 if check else 0) + 52
    cx, cy, cw, ch = L.win(b, (W - w) // 2 if x is None else x, y, w, h, title, True, ())
    sign(b, cx + 15, cy + 15, mark, col)
    for k, t in enumerate(lines):
        f = B if k == 0 else R
        if width(t, f) > cw - 55 - 12:
            raise SystemExit('o28: does not fit: ' + t)
        L.lab(b, cx + 55, cy + 27 + 18 * k, t, TXT, f)
    if check:
        TK.check(b, cx + 55, cy + 22 + 18 * len(lines), check, False)
    bx = cx + cw - 14
    for k, t in enumerate(reversed(buttons)):
        bw = max(90, width(t, B) + 28)
        bx -= bw
        TK.button(b, bx, cy + ch - 38, bw, t, 'normal', True, default=k == 0)
        bx -= 10
    if left:
        bw = width(left) + 28
        if cx + 14 + bw > bx:
            raise SystemExit('o28: the buttons meet: ' + left)
        TK.button(b, cx + 14, cy + ch - 38, bw, left, 'normal', True)
    return cx, cy, cw, ch


def back(files=True, note=True):
    b = L.desk()
    if note:
        L.note(b, 40, 60, 420, 300)
    if files:
        L.files(b, 150, 150, 600, 380)
    return b


def finish(b, prog='Файлы', run=('files', 'notepad'), menus=None):
    L.topbar(b, prog, L.FM if menus is None else menus)
    L.dock(b, run)
    return b


def c_menu(two):
    b = finish(back())
    OD.menu(b, 0, 23, SYS + ([('Перезагрузить…', '', 'normal'), ('Выключить…', '', 'hover')] if two else [('Выключить…', '', 'hover')]))
    L.arrow(b, 120, 23 + 4 + 24 * (7 if two else 6) + 8 * 3 + 12)
    return b


def c_ask():
    b = finish(back())
    box(b, 210, 470, 'Выключение', ['Выключить Malvina?', 'Система закроет программы и допишет файлы на диски.'],
        ['Отмена', 'Перезагрузить', 'Выключить'], '?', BLUE, 'При перезагрузке — безопасный режим')
    return b


def c_ask2():
    b = finish(back())
    box(b, 220, 450, 'Выключение', ['Выключить Malvina?', 'Система закроет программы и допишет файлы на диски.'], ['Отмена', 'Выключить'], '?', BLUE)
    return b


def c_save():
    b = L.desk()
    L.note(b, 40, 44, 620, 330, title='• readme.txt — Блокнот')
    box(b, 130, 430, 'Блокнот', ['Сохранить изменения в «readme.txt»?'], ['Отмена', 'Сохранить'], left='Не сохранять', x=130)
    box(b, 420, 470, 'Выключение', ['Жду, пока закроется программа «Блокнот»', 'У неё есть вопрос: ответьте в её окне.'], ['Отменить выключение'], 'i', BLUE)
    return finish(b, 'Блокнот', ('notepad',))


def c_hung():
    b = L.desk()
    L.win(b, 110, 70, 560, 400, 'Мастерская Мальвины', False)
    box(b, 230, 530, 'Выключение', ['Программа «Мастерская Мальвины» не отвечает', 'Если закрыть её сейчас, несохранённое в ней пропадёт.'],
        ['Закрыть программу', 'Подождать ещё'], left='Отменить выключение')
    return finish(b, 'Мастерская Мальвины', (), ())


def c_disk():
    b = L.desk()
    box(b, 220, 530, 'Выключение', ['Не удалось дописать файлы на SD2', 'Карта вынута или защищена. Верните её и повторите:', 'иначе последние изменения пропадут.'],
        ['Всё равно выключить', 'Повторить'], '!', RED, left='Отмена')
    return finish(b, 'Malvina', (), ())


def boot():
    f = open(os.path.join(L.HERE, '../../sdk/os/pics/Boot.mvp'), 'rb').read()
    p = L.mvp.unpack(f)
    p = np.asarray(p[0] if isinstance(p, tuple) else p).astype(np.int32).reshape(H, W)
    r, g, b = p >> 11, p >> 5 & 63, p & 31
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], -1)


def mid(b, f, px, y, s, c):
    FR.text(b, f, px, (W - FR.width(f, px, s)) // 2, y, s, c)


def c_off():
    b = boot()
    mid(b, B, 20, 484, 'Питание можно выключить', WHITE)
    mid(b, R, 14, 512, 'Любая клавиша — включить Malvina снова', (150, 164, 196))
    return b


def c_boot():
    b = boot()
    L._rect(b, 200, 470, 400, 8, (40, 54, 84))
    L._rect(b, 201, 471, 398, 6, (22, 32, 56))
    L._rect(b, 201, 471, 60, 6, (92, 140, 240))
    mid(b, R, 14, 504, 'Esc — меню,  F8 — безопасный режим', (150, 164, 196))
    return b


def c_safe():
    b = np.zeros((H, W, 3), np.int32)
    L._gradv(b, 0, 0, W, H, DK.TOP, DK.BOT)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    DK.desk_icon(b, 'sd', W - 44, 110, 'SD2')
    cx, cy, cw, ch = L.win(b, 130, 130, 540, 330, 'Безопасный режим', True, ('close',))
    sign(b, cx + 15, cy + 15, 'i', BLUE)
    for k, t in enumerate(('Malvina запущена в безопасном режиме', 'Вид обычный, программы при старте не открывались.',
                           'Программы с SD2, поставленные из каталога, не используются:', 'вместо них те, что в образе.')):
        L.lab(b, cx + 55, cy + 27 + 18 * k, t, TXT, B if k == 0 else R)
    FR.rect(b, cx + 55, cy + 102, cw - 70, 1, L.SEP)
    L.lab(b, cx + 55, cy + 126, 'Если система не запускалась, можно:', TXT)
    TK.check(b, cx + 55, cy + 138, 'Вернуть настройки по умолчанию', False)
    L.lab(b, cx + 79, cy + 172, 'Старые останутся в папке «Settings.old».', DIM)
    TK.check(b, cx + 55, cy + 184, 'Убрать программы, поставленные из каталога', False)
    L.lab(b, cx + 79, cy + 218, 'Потом их можно поставить снова. Документы не трогаются.', DIM)
    TK.button(b, cx + cw - 14 - 210, cy + ch - 38, 210, 'Исправить и перезагрузить', 'disabled', True)
    TK.button(b, cx + cw - 14 - 210 - 170, cy + ch - 38, 160, 'Продолжить работу', 'normal', True, default=True)
    finish(b, 'Malvina', (), ())
    t = 'Безопасный режим'
    FR.rect(b, W - 110 - width(t, B) - 16, 3, width(t, B) + 16, 17, ORANGE)
    L.lab(b, W - 110 - width(t, B) - 8, 16, t, WHITE, B)
    return b


def c_dark():
    L.TH = L.THEMES['night']
    b = c_ask()
    L.TH = None
    return b


def c_en():
    L.S = L.SMALL
    b = L.desk()
    L.files(b, 150, 150, 600, 380)
    finish(b, 'Files', ('files',), ('File', 'Edit', 'View', 'Help'))
    box(b, 210, 470, 'Switching off', ['Switch Malvina off?', 'The programs are closed and the files written to the disks first.'],
        ['Cancel', 'Restart', 'Switch off'], '?', BLUE, 'Restart into the safe mode')
    L.S = L.BIG
    return b


if __name__ == '__main__':
    OD.sheet('О28: «Выключить» и «Перезагрузить» (800×600, 1:1)',
             [('A1 (предлагаю): в меню у знака один пункт', c_menu(False)), ('A2: вопрос, в нём всё сразу', c_ask()),
              ('B1: два пункта в меню', c_menu(True)), ('B2: у каждого свой вопрос', c_ask2()),
              ('3: программа спрашивает о несохранённом', c_save()), ('4: программа не закрылась за 5 секунд', c_hung()),
              ('5: файлы не дописались', c_disk()), ('6: можно выключать', c_off())],
             ['Порядок: закрыть программы, дописать файлы на все диски, остановить систему. Сама плата питание не отключает, поэтому в конце экран 6.',
              '«Отмена» в вопросе программы (кадр 3) отменяет и выключение. Если ничего не открыто, всё проходит без окон 3–5.',
              'Перезагрузка идёт так же, но вместо экрана 6 система запускается снова.'], 'o28-power.png')
    OD.sheet('О28: безопасный режим (800×600, 1:1)',
             [('1: старт, подсказка на заставке', c_boot()), ('2: стол в безопасном режиме и окно, которое открывается само', c_safe()),
              ('3: вопрос о выключении в тёмной теме', c_dark()), ('4: он же по-английски, мелкий шрифт', c_en())],
             ['Вход: F8 на заставке или галочка в вопросе о выключении. Выход: обычная перезагрузка.',
              'В этом режиме настройки вида, Dock и автозапуска не читаются и не меняются; язык остаётся выбранный.',
              'Кадр 2: «Исправить и перезагрузить» нажимается, когда отмечена хотя бы одна галочка; Enter просто закрывает окно.'], 'o28-safe.png')
