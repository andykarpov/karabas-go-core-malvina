#!/usr/bin/env python3
"""О70.1 (proposed): «Общий доступ» — SD2 as a network folder (SMB) through the ZiFi32: off, on, a file being written, no module.
Writes o70-share.png."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O   # noqa: E402

TK, FR, R, B = O.TK, O.FR, O.R, O.B
TXT, ACC, WHITE, OFF = O.TXT, O.ACC, O.WHITE, O.OFF
DIM = (96, 104, 116)
GREEN, AMBER, GREY = (40, 130, 80), (180, 120, 20), (150, 156, 166)
NAME, MENUS = 'Общий доступ', ('Файл', 'Правка', 'Справка')


def tick(b, x, y, s, on, off=False):
    TK.rect(b, x, y, 14, 14, (150, 158, 172))
    TK.rect(b, x + 1, y + 1, 12, 12, ACC if on else WHITE)
    if on:
        for k in range(3):
            TK.rect(b, x + 3 + k, y + 6 + k, 1, 2, WHITE)
        for k in range(5):
            TK.rect(b, x + 6 + k, y + 7 - k, 1, 2, WHITE)
    TK.label(b, x + 22, y + 12, s, OFF if off else TXT)


def cell(state, dot, on, lines, bar=None, ro=False, ok=True):
    b = O.desk(prog=NAME, menus=MENUS, sd2=True)
    O.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = O.win(b, 150, 96, 500, 340, NAME, True, ('min', 'close'))
    TK.rect(b, cx + 16, cy + 19, 9, 9, dot)
    TK.label(b, cx + 34, cy + 28, state, TXT, B)
    TK.button(b, cx + cw - 16 - 120, cy + 11, 120, 'Остановить' if on else 'Включить', 'normal' if ok else 'disabled', True, default=not on and ok)
    TK.rect(b, cx + 16, cy + 48, cw - 32, 1, (214, 218, 224))
    y = cy + 72
    for lab, v, bold in lines:
        FR.text(b, R, 12, cx + 16, y, lab, DIM)
        TK.label(b, cx + 130, y, v, TXT, B if bold else R)
        y += 24
    if bar is not None:
        O.progress(b, cx + 130, y - 8, cw - 130 - 18, bar[0])
        FR.text(b, R, 12, cx + 130, y + 24, bar[1], DIM)
    tick(b, cx + 16, cy + ch - 92, 'Только чтение: по сети ничего не изменить', ro, not ok)
    TK.rect(b, cx, cy + ch - 62, cw, 1, (214, 218, 224))
    FR.text(b, R, 12, cx + 16, cy + ch - 40, 'Пароля нет: диск открыт всем в вашей сети, пока сервер включён.', DIM)
    FR.text(b, R, 12, cx + 16, cy + ch - 20, 'Закрыть окно — выключить сервер.', DIM)
    O.topbar(b, NAME, MENUS)
    return b


ADDR = [('Диск:', 'SD2, свободно 1,7 ГБ из 7,4', False), ('Windows:', '\\\\192.168.1.119\\SD2', True), ('Linux, macOS:', 'smb://192.168.1.119/SD2', True)]

def icon(n=48):
    """a folder, two arrows on it: to the network and back (drawn at 8x, reduced)"""
    from PIL import Image, ImageDraw
    s = 8
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def q(*a):
        return tuple(v * s for v in a)
    d.rounded_rectangle(q(3, 8, 22, 20), 3 * s, fill=(196, 146, 44))
    d.rounded_rectangle(q(3, 12, 45, 41), 3 * s, fill=(196, 146, 44))
    d.rounded_rectangle(q(3, 16, 45, 42), 3 * s, fill=(240, 194, 84), outline=(176, 128, 36), width=s)
    d.polygon(q(10, 24, 28, 24, 28, 20, 38, 26.5, 28, 28, 10, 28), fill=(57, 100, 176))
    d.polygon(q(38, 35, 20, 35, 20, 39, 10, 32.5, 20, 31, 38, 31), fill=(40, 130, 80))
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    O.sheet('О70.1, эскиз: «Общий доступ» — SD2 как сетевая папка (800×600, 1:1)',
            [('A: сервер выключен; сам при старте системы не включается', cell('Выключен', GREY, False, ADDR[:1] + [('Модуль:', 'ZiFi32, 192.168.1.119', False)])),
             ('B: включён, ждёт; адреса можно скопировать (Правка)', cell('Включён', GREEN, True, ADDR + [('Последнее:', 'прочитан Music/theme.mod, 214 КБ', False)])),
             ('C: с ПК записывают файл', cell('Включён', GREEN, True, ADDR + [('Пишется:', 'Pictures/photo.jpg', False)], bar=(0.55, '660 КБ из 1,2 МБ'))),
             ('D: на плате нет ZiFi32', cell('Нужен модуль ZiFi32', AMBER, False, ADDR[:1] + [('Модуль:', 'ZiFi32 не найден; ESP8266 сетевую папку не умеет', False)], ok=False))],
            ['Числа и адреса на эскизе — пример. Включение длится несколько секунд: сервер загружается в ESP32.',
             'Пока сервер включён, трекерная музыка через ESP32 не играет (так устроена прошивка модуля).',
               'Windows 11 Pro по умолчанию не пускает на папки без пароля: об этом — в «Справке», с тем, что изменить.'],
            'o70-share.png')
