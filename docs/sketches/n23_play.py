#!/usr/bin/env python3
"""Н2.3 sketches for approval: the player with a ZiFi32 (OS-PLAN Н2): MP3 / OGG / FLAC / AAC through the module, the
radio, a tracker module through the module's tracker, a playlist (M3U / PLS), «Открыть адрес…», no ZiFi32. One sheet,
800x600 screens 1:1, in the look of o7-media.png (its drawing reused).
    python3 docs/sketches/n23_play.py  ->  docs/sketches/n23-play.png
User 2026-12-13: formats stay open, without the module the player says it needs ZiFi32; with ZiFi32 XM / S3M / IT /
MOD through it; the radio both from M3U / PLS in Files and from «Открыть адрес…»."""
import os
import sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o7_media as M     # noqa: E402

O, TK, FR, R, B = M.O, M.TK, M.FR, M.R, M.B
TXT, DIM, ACC, WHITE, OFF = M.TXT, M.DIM, M.ACC, M.WHITE, M.OFF
MENUS = ('Файл', 'Воспроизведение', 'Справка')
BANDS = [0.55, 0.78, 0.9, 0.82, 0.7, 0.66, 0.6, 0.52, 0.47, 0.4, 0.36, 0.3, 0.24, 0.18, 0.12, 0.07]


def icon(kind):
    """the window's icon: the note tile, its colour by the source (a file through ZiFi32: green; the radio: red)"""
    col = {'esp': (60, 160, 120), 'radio': (210, 80, 70), 'mod': (150, 100, 200)}[kind]
    im = M.note_icon(48, 'wav')
    px = im.load()
    for y in range(48):
        for x in range(48):
            r, g, b, a = px[x, y]
            if a and (r, g, b) != (255, 255, 255) and r + g + b > 120:
                k = (r + g + b) / (70 + 140 + 220)
                px[x, y] = (int(col[0] * k), int(col[1] * k), int(col[2] * k), a)
    return im


def badge(b, x, y, s, col=(60, 150, 110)):
    """a small tag after the format line: where the sound is made"""
    w = FR.width(B, 10, s) + 10
    TK.rect(b, x, y, w, 15, col)
    FR.text(b, B, 10, x + 5, y + 11, s, WHITE)
    return w


def transport(b, cx, by, cw, playing=True, prev=True, vol=0.75):
    bx = cx + 16
    for k in ('prev', 'pause' if playing else 'play', 'stop', 'next'):
        wide = k in ('pause', 'play')
        M.tbutton(b, bx, by, k, default=wide, w=44 if wide else 34)
        bx += (44 if wide else 34) + 6
    FR.put(b, M.glyph('spk', (60, 66, 74)), cx + cw - 140, by + 4)
    M.slider(b, cx + cw - 116, by + 4, 100, vol)


def spectrum(b, x, y, bands, peaks=(0.86, 0.8)):
    """16 bands of the module's analysis (GET_VIS) and the peaks L / R beside them"""
    M.meters(b, x, y, bands, w=18, h=46, gap=4)
    for k, p in enumerate(peaks):
        M.meters(b, x + 16 * 22 + 8 + k * 14, y, [p], w=10, h=46, gap=0)
    FR.text(b, R, 11, x, y + 59, '60 Гц', DIM)
    FR.text(b, R, 11, x + 16 * 22 - 4 - FR.width(R, 11, '16 кГц'), y + 59, '16 кГц', DIM)
    FR.text(b, R, 11, x + 16 * 22 + 8, y + 59, 'L  R', DIM)


def player(b, x, y, title, name, info, tag, kind, pos=None, times=('', ''), extra=0, seek=True, live=None, playing=True):
    """the player's window with the ZiFi32's sound: the name, the format, where it plays; the spectrum; the place"""
    w, h = 420, 258 + extra
    cx, cy, cw, ch = O.win(b, x, y, w, h, 'Проигрыватель — ' + title, True)
    FR.put(b, icon(kind), cx + 16, cy + 14)
    TK.label(b, cx + 78, cy + 32, O.clip(name, B, 13, cw - 96), TXT, B)
    iw = TK.label(b, cx + 78, cy + 52, info, DIM)
    if tag:
        badge(b, cx + 78 + iw + 8, cy + 40, tag)
    yy = cy + 80
    spectrum(b, cx + 18, yy, BANDS)
    yy += 74
    if live:                                   # the radio: no place; on the air, the buffer
        FR.text(b, R, 12, cx + 16, yy + 13, live[0], DIM)
        lw = FR.width(R, 12, live[1])
        FR.text(b, R, 12, cx + cw - 16 - lw, yy + 13, live[1], DIM)
        O.progress(b, cx + cw - 16 - lw - 8 - 90, yy + 1, 90, live[2])
    else:
        FR.text(b, R, 12, cx + 16, yy + 13, times[0], DIM)
        FR.text(b, R, 12, cx + cw - 16 - FR.width(R, 12, times[1]), yy + 13, times[1], DIM)
        if seek:
            M.slider(b, cx + 54, yy, cw - 108, pos)
        else:                                  # the module's tracker: no seek (no TRACK_SET_POS): a bar, no thumb
            TK.rect(b, cx + 54, yy + 6, cw - 108, 4, (200, 205, 212))
            TK.rect(b, cx + 54, yy + 6, int((cw - 108) * pos), 4, ACC)
    transport(b, cx, yy + 40, cw, playing)
    return cx, cy, cw, ch


def cell_mp3():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 190, 130, 'вечер.mp3', 'Вечер — Квартет «Струны»', 'MP3 · 44,1 кГц · стерео · 320 кбит/с', 'ZiFi32',
           'esp', 0.42, ('1:39', '3:56'))
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def cell_radio():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 190, 130, 'Радио Мальвина', 'Радио Мальвина', 'Сейчас: Ночной экспресс — Огни', 'ZiFi32', 'radio',
           live=('в эфире 12:31 · MP3 · 128 кбит/с', 'буфер', 0.8))
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def cell_xm():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 190, 130, 'space_debris.xm', 'Space Debris', 'XM · трекер ZiFi32 · 125 BPM, темп 6', 'ZiFi32', 'mod',
           0.28, ('1:43', '6:08'), seek=False)
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def cell_list():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = player(b, 190, 60, 'радио.m3u (2 из 5)', 'Радио Мальвина', 'Сейчас: Ночной экспресс — Огни',
                            'ZiFi32', 'radio', live=('в эфире 0:42 · AAC · 64 кбит/с', 'буфер', 0.55), extra=140)
    ly = cy + 258 - 22
    TK.rect(b, cx, ly - 6, cw, 1, (214, 218, 224))
    items = [('1', 'Классика 24', 'http://…/classic'), ('2', 'Радио Мальвина', 'http://…/malvina'),
             ('3', 'Джаз на ночь', 'https://…/jazz'), ('4', 'вечер.mp3', '/disk/Музыка/вечер.mp3'),
             ('5', 'space_debris.xm', '/disk/Музыка/space_debris.xm')]
    lx, lw = cx + 12, cw - 24
    TK.rect(b, lx, ly, lw, 5 * 24 + 2, (255, 255, 255))
    TK.frame(b, lx, ly, lw, 5 * 24 + 2, (200, 205, 212), cut=False)
    for k, (n, t, s) in enumerate(items):
        yy = ly + 1 + k * 24
        cur = k == 1
        if cur:
            TK.rect(b, lx + 1, yy, lw - 2, 24, M.O.ACC_L if False else (220, 230, 246))
            FR.put(b, M.glyph('play', ACC, 12), lx + 6, yy + 6)
        FR.text(b, R, 12, lx + 22, yy + 16, n, DIM)
        FR.text(b, B if cur else R, 13, lx + 40, yy + 16, t, TXT)
        FR.text(b, R, 11, lx + lw - 8 - FR.width(R, 11, s), yy + 16, s, OFF)
    O.new_mark(b, cx + cw - 70, ly - 20)
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def cell_url():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = player(b, 190, 130, 'вечер.mp3', 'Вечер — Квартет «Струны»',
                            'MP3 · 44,1 кГц · стерео · 320 кбит/с', 'ZiFi32', 'esp', 0.42, ('1:39', '3:56'))
    aw, ah = 440, 232
    ax, ay = (800 - aw) // 2, 200
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, O.DK.STB, ax, ay, aw, ah, 'Открыть адрес', True, buttons=('close',))
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, (247, 247, 247))
    x0, y0 = ax + 16, ay + 25
    TK.label(b, x0, y0 + 24, 'Адрес звука, радио или списка (http, https, M3U, PLS):')
    TK.field(b, x0, y0 + 34, aw - 32, 'https://stream.example.org/live.mp3', 'focus')
    TK.label(b, x0, y0 + 80, 'Недавние:', DIM)
    rec = ['http://radio.example.net/malvina', 'https://music.example.org/вечер.mp3', 'http://example.com/jazz.pls']
    TK.rect(b, x0, y0 + 88, aw - 32, 3 * 22 + 2, (255, 255, 255))
    TK.frame(b, x0, y0 + 88, aw - 32, 3 * 22 + 2, (200, 205, 212), cut=False)
    for k, s in enumerate(rec):
        TK.label(b, x0 + 8, y0 + 89 + k * 22 + 16, s, TXT)
    TK.button(b, ax + aw - 14 - 110, ay + ah - 40, 110, 'Открыть', 'normal', True, default=True)
    TK.button(b, ax + aw - 14 - 110 - 10 - 100, ay + ah - 40, 100, 'Отмена', 'normal', True)
    O.new_mark(b, ax + aw + 6, ay + 6)
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def cell_none():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    w, h = 420, 244
    cx, cy, cw, ch = O.win(b, 190, 150, w, h, 'Проигрыватель — вечер.mp3', True)
    FR.put(b, icon('esp'), cx + 16, cy + 14)
    TK.label(b, cx + 78, cy + 32, 'вечер.mp3', TXT, B)
    TK.label(b, cx + 78, cy + 52, 'MP3 · 7,2 МБ', DIM)
    TK.rect(b, cx + 16, cy + 76, cw - 32, 50, (252, 244, 230))
    TK.frame(b, cx + 16, cy + 76, cw - 32, 50, (230, 190, 120), cut=False)
    FR.put(b, TK.mark('disc', (230, 160, 40), 16), cx + 26, cy + 84)
    TK.label(b, cx + 30, cy + 97, '!', WHITE, B)
    TK.label(b, cx + 52, cy + 96, 'MP3 играет модуль ZiFi32 — его нет.', TXT, B)
    TK.label(b, cx + 52, cy + 116, 'Без него: WAV, MOD, MIDI.', DIM)
    yy = cy + 140
    TK.rect(b, cx + 54, yy + 6, cw - 108, 4, (220, 223, 228))
    FR.text(b, R, 12, cx + 16, yy + 13, '0:00', OFF)
    FR.text(b, R, 12, cx + cw - 16 - FR.width(R, 12, '—'), yy + 13, '—', OFF)
    by = yy + 34
    bx = cx + 16
    for k in ('prev', 'play', 'stop', 'next'):
        wide = k == 'play'
        TK.button(b, bx, by, 44 if wide else 34, '', 'disabled' if k in ('play', 'stop') else 'normal', True)
        FR.put(b, M.glyph(k, (170, 176, 186) if k in ('play', 'stop') else (44, 50, 60)), bx + ((44 if wide else 34) - 16) // 2, by + 4)
        bx += (44 if wide else 34) + 6
    M.topbar(b, 'Проигрыватель', MENUS)
    return b


def main():
    O.sheet('Н2.3, эскизы: проигрыватель с ZiFi32 (800×600, 1:1)',
            [('A: MP3 (OGG, FLAC, AAC, M4A — так же): декодирует ZiFi32; спектр 16 полос и пики L / R от модуля', cell_mp3()),
             ('B: радио: станция, «Сейчас» — название из потока; вместо ползунка — время в эфире и буфер', cell_radio()),
             ('C: XM / S3M / MOD трекером ZiFi32: место без ручки (перемотки у трекера нет), один проход', cell_xm()),
             ('D: список M3U / PLS: окно ниже на строки списка; Enter / двойной щелчок — играть строку', cell_list()),
             ('E: «Файл → Открыть адрес…» (Ctrl+L, первая строка меню): адрес, недавние (10)', cell_url()),
             ('F: нет ZiFi32: файл открыт, сказано, чем он играет; «предыдущий / следующий» — соседи в папке', cell_none())],
            ['Без ZiFi32 — как сейчас: WAV и MOD играет программа, MIDI — синтезатор платы. При ZiFi32 MOD (как решено) — его трекером (C: спектр вместо уровней каналов).',
             'ZiFi32: MP3, OGG, FLAC, AAC, M4A, XM, S3M, MOD; радио, файлы по адресу; WAV и MIDI — по-прежнему свои. Значок «ZiFi32» у формата.',
             'Сообщения в окне (как F): «… играет модуль ZiFi32 — его нет», «Формат IT ZiFi32 не играет» (прошивка c056ba8: нет IT), «Нет сети: Wi-Fi — в «Настройках»»,',
             '«Подключение…» (вместо «Сейчас», полоса буфера идёт), «Поток оборвался» (ошибка C2; в списке — следующая строка), «Не удалось разобрать файл» (C1 / не модуль).',
             '«Файлы» открывают Проигрывателю .mp3 .ogg .flac .aac .m4a .xm .s3m .it .m3u .pls (без ZiFi32 — тоже, F). Пробел — пауза (радио: пауза = тишина, поток стоит), ← → ±5 с (не трекер).',
             'Громкость окна при ZiFi32 — громкость модуля (0,5 дБ); пики L / R и спектр — до громкости. Список: строки — имена из #EXTINF / TitleN, иначе файл; недавние адреса — /System/play.ini.'],
            'n23-play.png')


if __name__ == '__main__':
    main()
