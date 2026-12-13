#!/usr/bin/env python3
"""Н1.6 (proposed): «Взять время из сети» on the page «Дата и время» of «Настройки» (the frame of n15-net.png), and the
time zone needed by a local board clock too (the network gives UTC). Writes n16-time.png. Uses n15_net.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import n15_net as N   # noqa: E402

O, TK, FR, DS, M = N.O, N.TK, N.FR, N.DS, N.M
R, B, TXT, ACC, WHITE, OFF, DIM, OK, BAD = N.R, N.B, N.TXT, N.ACC, N.WHITE, N.OFF, N.DIM, N.OK, N.BAD


def page():
    b = O.desk(prog='Настройки', menus=('Файл', 'Правка', 'Справка'))
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 40, 50, 680, 460, 'Настройки — Дата и время', True, buttons=('close',))
    TK.rect(b, cx, cy, 170, ch, O.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    tabs = ['Язык и клавиатура', 'Дата и время', 'Звук', 'Сеть', 'О системе']
    icons = ['term', 'clock', 'note', 'net', 'settings']
    for k, n in enumerate(tabs):
        yy = cy + 10 + k * 36
        if k == 1:
            TK.rect(b, cx + 4, yy, 161, 32, ACC)
        if icons[k] == 'note':
            FR.put(b, M.note_icon(24, 'wav'), cx + 10, yy + 4)
        elif icons[k] == 'net':
            FR.put(b, N.wifi_icon(24), cx + 10, yy + 4)
        else:
            DS.put(b, O.prog_icon(icons[k], 24), cx + 10, yy + 4)
        TK.label(b, cx + 42, yy + 21, n, WHITE if k == 1 else TXT)
    TK.label(b, cx + 190, cy + 30, 'Дата и время', TXT, B)
    return b, cx + 190, cy + 50, cw - 210, ch


def cell(utc=True, net='ok', done=None, pressed=False):
    """net: 'ok' (a module joined), 'wait' (asked: the button off, the text), 'none' (no network)"""
    b, x, y, w, h = page()
    TK.label(b, x, y + 17, 'Дата:')
    O.spin(b, x + 140, y, 44, '13')
    O.drop(b, x + 190, y, 110, 'декабря')
    O.spin(b, x + 306, y, 60, '2026')
    TK.label(b, x, y + 51, 'Время:')
    O.spin(b, x + 140, y + 34, 44, '15')
    TK.label(b, x + 188, y + 51, ':')
    O.spin(b, x + 196, y + 34, 44, '42')
    TK.button(b, x + 306, y + 34, 110, 'Установить', 'normal', True)
    # the new row: the network's time
    TK.label(b, x, y + 85, 'Из сети:', TXT if net != 'none' else OFF)
    st = 'disabled' if net in ('none', 'wait') else 'pressed' if pressed else 'normal'
    TK.button(b, x + 140, y + 68, 150, 'Взять время', st, True)
    if net == 'none':
        TK.label(b, x + 300, y + 85, 'нет сети (страница «Сеть»)', OFF)
    elif net == 'wait':
        TK.label(b, x + 300, y + 85, 'спрашиваю модуль…', DIM)
    elif done:
        TK.rect(b, x + 300, y + 77, 8, 8, OK)
        TK.label(b, x + 314, y + 85, done, TXT)
    else:
        TK.label(b, x + 300, y + 85, 'SNTP через ESP8266', DIM)
    TK.label(b, x, y + 119, 'Часы платы:')
    TK.radio(b, x + 140, y + 106, 'по местному времени (как у других ядер)', not utc)
    TK.radio(b, x + 140, y + 130, 'по UTC', utc)
    TK.label(b, x, y + 171, 'Часовой пояс:')
    O.drop(b, x + 140, y + 154, 250, 'UTC+3 — Москва, Стамбул')
    if not utc:
        FR.text(b, R, 12, x + 140, y + 196, 'часам платы не нужен: только для времени из сети', DIM)
    TK.label(b, x, y + 232, 'Дата и время — по кнопке «Установить» (пока поля правят, они не', DIM)
    TK.label(b, x, y + 250, 'идут) или «Взять время»; остальное — сразу. Часы общие для всех', DIM)
    TK.label(b, x, y + 268, 'ядер платы (MCU).', DIM)
    O.topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def main():
    O.sheet('Н1.6, эскиз: «Взять время из сети» на странице «Дата и время» (800×600, 1:1)',
            [('A: часы по UTC, сеть есть: строка «Из сети» — кнопка и откуда время', cell()),
             ('B: после нажатия: часы поставлены (время — в полях выше и в строке сверху)', cell(done='установлено: 15:42:07')),
             ('C: часы платы местные: пояс теперь всегда активен — сеть даёт UTC', cell(utc=False, done='установлено: 15:42 (UTC+3)')),
             ('D: сети нет — кнопка неактивна, подсказка куда идти', cell(net='none'))],
            ['Новая строка «Из сети:» между «Время» и «Часы платы»: «Взять время» — mv_net_time (SNTP модуля ESP8266, UTC)',
             'в рабочей задаче (окно живо; модуль отвечает до ~1 с после подключения), затем mv_clock_set; то же, что date -n.',
             'Часы «по UTC»: время ставится как есть. Часы «по местному» (по умолчанию): UTC + пояс — поэтому пояс больше',
             'не гасится в местном режиме (сейчас там «не нужен»), а с пометкой «только для времени из сети».',
             'Пока модуль отвечает — кнопка неактивна, «спрашиваю модуль…»; ошибка — окно сообщения, как у «Установить».'],
            'n16-time.png')


if __name__ == '__main__':
    main()
