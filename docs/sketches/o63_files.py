#!/usr/bin/env python3
"""О63 (proposed): a file to and from a Commodore's or an Atari's BBS in «BBS»: Punter C1, XMODEM. Writes o63-files.png.
Neither tells the file's name, its size or that it begins: the user does. The screens shown are made up here."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o63_petscii as S   # noqa: E402

B, I, O, TK, FR = S.B, S.I, S.O, S.TK, S.FR
ON = '● на связи 00:03:20'
MENU = [('Список BBS', 'Alt+D', 'normal'), ('Позвонить ещё раз', 'Alt+R', 'disabled'), ('Принять файл…', '', 'hover'), ('Отправить файл…', '', 'normal'),
        ('Повесить трубку', 'Alt+H', 'normal')]


def under(info='PETSCII 40×25    F11 — во весь экран'):
    b = B.desk()
    B.session(b, S.commodore().arr(cur=(21, 22)), 'пример', ON, info)
    return b


def popup(b, x, y, w, t):
    TK.field(b, x, y, w, t, 'normal')
    FR.put(b, TK.mark('down', I.TXT), x + w - 22, y + 4)


def buttons(b, ax, ay, aw, ah, ok):
    TK.button(b, ax - 1 + aw - 14 - 120, ay - 25 + ah - 40, 120, ok, 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 230, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)


def cell_menu():
    b = under()
    mx = O.topbar(b, 'BBS', B.MENUS, open_menu='Связь')
    O.menu(b, mx, 24, MENU, w=250)
    return b


def cell_recv():
    b = under()
    aw, ah = 420, 218
    ax, ay = O.dialog(b, 'Принять файл', aw, ah)
    TK.label(b, ax + 16, ay + 30, 'Имя:')
    TK.field(b, ax + 110, ay + 13, aw - 128, 'game.prg', 'focus')
    TK.label(b, ax + 16, ay + 66, 'Протокол:')
    popup(b, ax + 110, ay + 49, aw - 128, 'Punter C1 (Commodore)')
    FR.text(b, I.R, 11, ax + 16, ay + 104, 'Сначала начните передачу на станции и выберите там тот же', I.DIM)
    FR.text(b, I.R, 11, ax + 16, ay + 120, 'протокол. Имени файла станция не сообщает.', I.DIM)
    buttons(b, ax, ay, aw, ah, 'Принять')
    O.topbar(b, 'BBS', B.MENUS)
    return b


def cell_send():
    b = under()
    aw, ah = 420, 218
    ax, ay = O.dialog(b, 'Отправить файл', aw, ah)
    TK.label(b, ax + 16, ay + 30, 'Файл:')
    FR.text(b, I.B, 13, ax + 110, ay + 30, 'game.prg', I.TXT)
    FR.text(b, I.R, 13, ax + 180, ay + 30, '38 КБ', I.DIM)
    TK.label(b, ax + 16, ay + 66, 'Протокол:')
    popup(b, ax + 110, ay + 49, aw - 128, 'Punter C1 (Commodore)')
    TK.label(b, ax + 16, ay + 102, 'Вид файла:')
    popup(b, ax + 110, ay + 85, aw - 128, 'PRG — программа')
    FR.text(b, I.R, 11, ax + 16, ay + 138, 'Станция должна уже ждать файл.', I.DIM)
    buttons(b, ax, ay, aw, ah, 'Отправить')
    O.topbar(b, 'BBS', B.MENUS)
    return b


def cell_go():
    b = under('PETSCII 40×25    Punter C1')
    aw, ah = 420, 180
    ax, ay = O.dialog(b, 'Приём файла', aw, ah)
    FR.text(b, I.B, 13, ax + 16, ay + 28, 'game.prg', I.TXT)
    FR.text(b, I.R, 11, ax + 16, ay + 46, 'на SD2, в папку Downloads', I.DIM)
    TK.rect(b, ax + 16, ay + 60, aw - 34, 14, (228, 231, 236))
    FR.text(b, I.R, 12, ax + 16, ay + 94, '17 КБ', I.TXT)
    TK.button(b, ax - 1 + aw - 14 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'BBS', B.MENUS)
    return b


if __name__ == '__main__':
    O.sheet('О63, эскиз: файлы в «BBS» для станций Commodore и Atari (800×600, 1:1); экраны станций придуманы для эскиза',
            [('A. Меню «Связь»: новый пункт «Принять файл…»', cell_menu()),
             ('B. Приём: имя и протокол задаёт пользователь', cell_recv()),
             ('C. Отправка: после выбора файла; «Вид файла» — только у Punter', cell_send()),
             ('D. Идёт приём: прежнее окно; размер неизвестен, полоса пуста', cell_go())],
            ['ZMODEM сам говорит, что начал, и называет файл. Punter C1 и XMODEM этого не умеют, поэтому нужны окна B и C.',
             'Протоколы: Punter C1 (Commodore) и XMODEM (обе машины); первым стоит свой для вида станции. XMODEM дополняет файл до 128 байтов.',
             'В ANSI-станциях окна те же, но первым — XMODEM; ZMODEM, как и раньше, начинается сам.'],
            'o63-files.png')
