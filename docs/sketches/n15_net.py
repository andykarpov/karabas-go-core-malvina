#!/usr/bin/env python3
"""Н1.5 (proposed): the network manager = the page «Сеть» of «Настройки» (the layout of o7-media.png F: the side
list with 24-pixel icons, rows of 36): the two modules (ESP8266, ZiFi32 = ESP32), their state, a network and its
password for each (mv_net_status / mv_net_scan / mv_net_join, OS-API net 5-7). Writes n15-net.png."""
import os
import sys
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O      # noqa: E402
import o7_media as M     # noqa: E402

TK, FR, DS, R, B = O.TK, O.FR, O.DS, O.R, O.B
ACC, TXT, OFF, WHITE = O.ACC, O.TXT, O.OFF, O.WHITE
DIM = (96, 104, 116)
OK = (46, 140, 70)
BAD = (196, 52, 44)


def wifi_icon(n, col=(58, 110, 190), bg=True):
    """the page's icon: a rounded blue square with Wi-Fi arcs (as the other pages' 24)"""
    k = 8
    im = Image.new('RGBA', (n * k, n * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    s = n * k
    if bg:
        d.rounded_rectangle((k, k, s - k, s - k), radius=4 * k, fill=col)
        fg = (255, 255, 255, 255)
    else:
        fg = col + (255,)
    cx, cy = s // 2, int(s * 0.74)
    for r in (0.20, 0.36, 0.52):
        rr = int(s * r)
        d.arc((cx - rr, cy - rr, cx + rr, cy + rr), 225, 315, fill=fg, width=int(s * 0.075))
    rr = int(s * 0.06)
    d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), fill=fg)
    return im.resize((n, n), Image.LANCZOS)


def bars(b, x, y, level, col=TXT):
    """the signal: 4 bars, level 0..4"""
    for i in range(4):
        h = 4 + 3 * i
        TK.rect(b, x + i * 5, y + 14 - h, 3, h, col if i < level else (200, 205, 212))


def lock(b, x, y, col=DIM):
    im = Image.new('RGBA', (96, 96), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.arc((26, 8, 70, 56), 180, 360, fill=col + (255,), width=9)
    d.rectangle((26, 30, 34, 50), fill=col + (255,))
    d.rectangle((62, 30, 70, 50), fill=col + (255,))
    d.rounded_rectangle((16, 44, 80, 90), radius=8, fill=col + (255,))
    FR.put(b, im.resize((12, 12), Image.LANCZOS), x, y)


def page(title='Сеть'):
    b = O.desk(prog='Настройки', menus=('Файл', 'Правка', 'Справка'))
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 40, 50, 680, 460, 'Настройки — ' + title, True, buttons=('close',))
    TK.rect(b, cx, cy, 170, ch, O.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    tabs = ['Язык и клавиатура', 'Дата и время', 'Звук', 'Сеть', 'О системе']
    icons = ['term', 'clock', 'note', 'net', 'settings']
    for k, n in enumerate(tabs):
        yy = cy + 10 + k * 36
        if k == 3:
            TK.rect(b, cx + 4, yy, 161, 32, ACC)
        if icons[k] == 'note':
            FR.put(b, M.note_icon(24, 'wav'), cx + 10, yy + 4)
        elif icons[k] == 'net':
            FR.put(b, wifi_icon(24), cx + 10, yy + 4)
        else:
            DS.put(b, O.prog_icon(icons[k], 24), cx + 10, yy + 4)
        TK.label(b, cx + 42, yy + 21, n, WHITE if k == 3 else TXT)
    TK.label(b, cx + 190, cy + 30, 'Сеть', TXT, B)
    return b, cx + 190, cy, cw - 210, ch


def module(b, x, y, w, name, what, state, lines, buttons, off=False):
    """a module's block: the name (bold), what it is (grey), the state (a dot + text), detail lines, buttons"""
    TK.label(b, x, y + 13, name, OFF if off else TXT, B)
    TK.label(b, x + FR.width(B, 13, name) + 10, y + 13, what, OFF)
    dot, text = state
    TK.rect(b, x + 2, y + 27, 8, 8, dot)
    TK.label(b, x + 18, y + 36, text, OFF if off else TXT)
    yy = y + 36
    for a, v in lines:
        yy += 20
        TK.label(b, x + 18, yy, a, DIM)
        TK.label(b, x + 118, yy, v, OFF if off else TXT)
    bx = x + 18
    for t, st in buttons:
        bw = FR.width(R, 13, t) + 36
        TK.button(b, bx, yy + 14, bw, t, st, True)
        bx += bw + 10
    return yy + 14 + (40 if buttons else 10)


def cell_a():
    b, x, y, w, h = page()
    yy = y + 50
    yy = module(b, x, yy, w, 'Wi-Fi ESP8266', 'сокеты, до 5 соединений', (OK, 'Подключено к «M-WiFinkA»'),
                [('Адрес:', '192.168.1.118'), ('Соединений:', '2 из 5')],
                [('Выбрать сеть…', 'normal'), ('Отключить', 'normal')])
    TK.rect(b, x, yy - 6, w, 1, (220, 224, 230))
    yy = module(b, x, yy + 6, w, 'ZiFi32 (ESP32)', 'HTTPS, HTTP, gopher', (OK, 'Подключено к «M-WiFinkA»'),
                [('Адрес:', '192.168.1.119')],
                [('Выбрать сеть…', 'normal'), ('Отключить', 'normal')])
    FR.text(b, R, 12, x, yy + 2, 'Время по сети (SNTP через ESP8266): 13.12.2026 00:48.', DIM)
    O.topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def chooser(b, title, sel, pwd, state=None):
    """the dialog «Выбрать сеть»: the list (signal, lock, name), Обновить, the password, Подключить / Отмена"""
    aw, ah = 420, 340
    cx, cy = O.dialog(b, title, aw, ah)
    x, y = cx + 16, cy + 14
    TK.label(b, x, y + 13, 'Найденные сети:')
    TK.button(b, x + aw - 32 - 100, y, 100, 'Обновить', 'normal', True)
    nets = [('M-WiFinkA', 4, True), ('M-WiFinkA_Plus', 2, True), ('K-WiFinkA', 1, True), ('cafe-free', 1, False)]
    lx, ly, lw = x, y + 32, aw - 34
    TK.rect(b, lx, ly, lw, 4 * 22 + 2, O.TK.FIELD)
    TK.frame(b, lx, ly, lw, 4 * 22 + 2, O.TK.LINE, cut=False)
    for k, (n, lv, sec) in enumerate(nets):
        ry = ly + 1 + 22 * k
        on = k == sel
        if on:
            TK.rect(b, lx + 1, ry, lw - 2, 22, ACC)
        c = WHITE if on else TXT
        bars(b, lx + 8, ry + 4, lv, c)
        if sec:
            lock(b, lx + 34, ry + 5, WHITE if on else DIM)
        TK.label(b, lx + 54, ry + 16, n, c)
        if k == 0 and not on:
            TK.label(b, lx + lw - 110, ry + 16, 'подключено', OK)
    py = ly + 4 * 22 + 18
    TK.label(b, x, py + 17, 'Пароль:')
    TK.field(b, x + 70, py, 230, pwd, 'focus' if state is None else 'normal')
    TK.check(b, x + 312, py + 4, 'показать', False)
    sy = py + 40
    if state == 'busy':
        TK.label(b, x, sy + 13, 'Подключение к «M-WiFinkA»…', TXT)
        O.progress(b, x, sy + 22, aw - 34, 0.35)
        FR.text(b, R, 12, x, sy + 50, 'до 20 с; окно можно закрыть', DIM)
    elif state == 'bad':
        TK.label(b, x, sy + 13, 'Не подключилось: неверный пароль', BAD)
        TK.label(b, x, sy + 31, 'или сеть вне досягаемости.', BAD)
    else:
        FR.text(b, R, 12, x, sy + 13, 'Сеть и пароль запоминаются: при запуске — сама.', DIM)
    by = cy + ah - 25 - 40
    TK.button(b, cx + aw - 15 - 100, by, 100, 'Отмена', 'normal', True)
    TK.button(b, cx + aw - 15 - 210, by, 100, 'Подключить', 'disabled' if state == 'busy' else 'normal', True, default=True)


def cell_b():
    b, x, y, w, h = page()
    yy = module(b, x, y + 50, w, 'Wi-Fi ESP8266', 'сокеты, до 5 соединений', (OK, 'Подключено к «M-WiFinkA»'),
                [('Адрес:', '192.168.1.118'), ('Соединений:', '2 из 5')], [('Выбрать сеть…', 'normal'), ('Отключить', 'normal')])
    chooser(b, 'Сеть для ZiFi32 (ESP32)', 0, '••••••••••')
    O.topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def cell_c():
    b, x, y, w, h = page()
    module(b, x, y + 50, w, 'Wi-Fi ESP8266', 'сокеты, до 5 соединений', (OK, 'Подключено к «M-WiFinkA»'),
           [('Адрес:', '192.168.1.118'), ('Соединений:', '2 из 5')], [('Выбрать сеть…', 'normal'), ('Отключить', 'normal')])
    chooser(b, 'Сеть для ZiFi32 (ESP32)', 0, '••••••', 'bad')
    O.topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def cell_d():
    b, x, y, w, h = page()
    yy = module(b, x, y + 50, w, 'Wi-Fi ESP8266', 'сокеты, до 5 соединений', ((214, 160, 40), 'Не подключено'),
                [], [('Выбрать сеть…', 'normal')])
    TK.rect(b, x, yy - 6, w, 1, (220, 224, 230))
    yy = module(b, x, yy + 6, w, 'ZiFi32 (ESP32)', 'HTTPS, HTTP, gopher', ((190, 194, 200), 'Нет на этой плате'),
                [], [], off=True)
    FR.text(b, R, 12, x, yy + 8, 'Без ZiFi32 HTTPS — своей TLS через ESP8266 (медленно: рукопожатие 9–60 с).', DIM)
    O.topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def main():
    O.sheet('Н1.5, эскиз: менеджер сетей — страница «Сеть» в «Настройках» (800×600, 1:1)',
            [('A: оба модуля подключены: сеть, адрес, кнопки на каждый модуль', cell_a()),
             ('B: «Выбрать сеть…» у ZiFi32: найденные сети (сигнал, замок), пароль', cell_b()),
             ('C: неверный пароль или сеть недоступна (прошивка их не различает)', cell_c()),
             ('D: ESP8266 не подключён, ZiFi32 на плате нет', cell_d())],
            ['Страница «Сеть» в «Настройках» (не отдельная программа): каждый модуль — свой блок, сеть у каждого своя.',
             'Выбрать сеть… — окно со списком (mv_net_scan) и паролем; «Подключить» — mv_net_join; ESP8266 помнит сеть сам,',
             'ZiFi32 — в /disk/System/esp32.net. «Отключить» — mv_net_join(модуль, NULL): до следующего выбора не подключается.',
             'Сеть без пароля (без замка) — поле пароля неактивно. Состояние обновляется раз в 2 с (mv_net_status).',
             'Значок сети в строке сверху (как громкость) — не в Н1.5: отдельной правкой wm, если нужен.'],
            'n15-net.png')


def sig_icon(level, sec, col=(30, 34, 40)):
    """a list row's icon 16: the signal bars (level 0..4) and, with a password, a lock at the right"""
    k = 8
    im = Image.new('RGBA', (16 * k, 16 * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for i in range(4):
        h = (4 + 3 * i) * k // 2 + 2 * k
        x = int((0.5 + i * 2.4) * k)
        c = col + (255,) if i < level else (190, 195, 202, 255)
        d.rectangle((x, 14 * k - h, x + int(1.6 * k) - 1, 14 * k - 1), fill=c)
    if sec:
        lc = (96, 104, 116, 255)
        d.arc((11 * k, 5 * k, 15 * k, 10 * k), 180, 360, fill=lc, width=k)
        d.rectangle((11 * k, 7 * k + k // 2, 12 * k - 1, 9 * k), fill=lc)
        d.rectangle((14 * k, 7 * k + k // 2, 15 * k - 1, 9 * k), fill=lc)
        d.rounded_rectangle((10 * k + k // 2, 9 * k, 15 * k + k // 2, 14 * k - 1), radius=k, fill=lc)
    return im.resize((16, 16), Image.LANCZOS)


def emit_icons(path):
    """apps/settings/nicons.h (committed): the page's 16 (Wi-Fi), the networks' rows: level 0..4, then with a lock"""
    import numpy as np

    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]

    ims = [wifi_icon(16)] + [sig_icon(lv, False) for lv in range(5)] + [sig_icon(lv, True) for lv in range(5)]
    out = ['/* generated by docs/sketches/n15_net.py --icons (the approved sketch n15-net.png): do not edit.',
           ' * ARGB4444 16 x 16: [0] the page «Сеть», [1 + level] a network (signal 0..4), [6 + level] the same with a password. */',
           'static const uint16_t nicon16[%d][16 * 16] = {' % len(ims)]
    for im in ims:
        v = words(im)
        out.append('\t{ ' + ', '.join('0x%04X' % int(x) for x in v.flatten()) + ' },')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
