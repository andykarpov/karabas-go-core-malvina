#!/usr/bin/env python3
"""О66 (proposed): «Меш-чат» 1.1, the window «Имя узла…»: the menu, the window, a short name too long, the node restarting.
Writes o66-mesh-name.png. Uses o64_mesh.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o64_mesh as M   # noqa: E402

O, TK, FR = M.O, M.TK, M.FR
R, B, TXT, DIM, BAD, WARN = M.R, M.B, M.TXT, M.DIM, M.BAD, M.WARN
LINES = [('14:01', None, 'Узел на связи: настройки приняты, узлов 6'), ('14:03', 'Дача', 'всем привет, кто слышит?', '2 хопа, SNR 6.5')]


def back(status=M.UP, lines=LINES, field=True):
    b, cx, cy, cw, ch = M.base('#LongFast', M.ROWS, 1, status, {2: 3})
    M.talk(b, cx + 170, cy + 10, cw - 180, ch - 54, lines)
    M.field(b, cx, cy, cw, ch, '', 'focus' if field else 'normal', '0 / 200')
    return b


def cell_menu():
    b = back()
    O.topbar(b, M.NAME, M.MENUS)
    O.menu(b, 90, 24, [('Спросить узел сейчас', 'Ctrl+R', 'normal'), ('Имя узла…', '', 'hover'), None, ('Закрыть', 'Ctrl+Q', 'normal')], w=250)
    return b


def cell_dialog(name, short, focus, nb, sb, bad=False):
    b = back(field=False)
    aw, ah = 400, 232
    ax, ay = O.dialog(b, 'Имя узла', aw, ah)
    for k, (lab, v, w, cnt, over) in enumerate([('Имя:', name, 226, '%d / 39' % nb, False), ('Коротко:', short, 80, '%d / 4' % sb, bad)]):
        TK.label(b, ax + 16, ay + 30 + 36 * k, lab)
        TK.field(b, ax + 96, ay + 13 + 36 * k, w, v, 'focus' if k == focus else 'normal')
        FR.text(b, R, 11, ax + 96 + w + 10, ay + 29 + 36 * k, cnt, BAD if over else DIM)
    FR.text(b, R, 12, ax + 16, ay + 100, 'Счёт в байтах: русская буква — 2, латинская — 1.', DIM)
    FR.text(b, R, 12, ax + 16, ay + 120, 'Имя хранит узел, его видят все в сети.', DIM)
    FR.text(b, R, 12, ax + 16, ay + 140, 'После смены узел перезапустится, связь вернётся сама.', DIM)
    TK.button(b, ax - 1 + aw - 14 - 110, ay - 25 + ah - 40, 110, 'Сменить', 'disabled' if bad else 'normal', True, default=not bad)
    TK.button(b, ax - 1 + aw - 14 - 110 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, M.NAME, M.MENUS)
    return b


def cell_after():
    b = back((WARN, 'Узел перезапускается…', 'узлов: 6, на связи: 4'),
             LINES + [('14:05', None, 'Имя узла: Малина на даче (MLDA). Узел перезапускается')])
    O.topbar(b, M.NAME, M.MENUS)
    return b


if __name__ == '__main__':
    O.sheet('О66, эскиз: «Меш-чат» 1.1 — окно «Имя узла…» (800×600, 1:1)',
            [('A: пункт в меню «Файл»; без узла неактивен', cell_menu()),
             ('B: окно: то, что узел сказал о себе, можно поправить', cell_dialog('Малина на даче', 'MLDA', 0, 26, 4)),
             ('C: короткое имя длиннее 4 байт: счёт красный, «Сменить» неактивна', cell_dialog('Малина на даче', 'МЛДА', 1, 26, 8, True)),
             ('D: имя отправлено, узел перезапускается; потом строка состояния — с новым именем', cell_after())],
            ['Предел задаёт сам узел: имя до 39 байт (около 19 русских букв), короткое до 4 байт (4 латинские или 2 русские).',
             'Пустым имя быть не может: «Сменить» тогда тоже неактивна. Ничего не изменили — узел не трогаем.',
             'Остальное в узле (позывной радиолюбителя, регион, каналы, ключи) остаётся как было.'],
            'o66-mesh-name.png')
