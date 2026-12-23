#!/usr/bin/env python3
"""О43 (proposed): «Чат IRC» for irc.karabas.uk: the menu «Канал» with the server's permanent channels; «Подключение»
with the nick's password. Writes o43-irc.png. Uses n16_irc.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import n16_irc as I   # noqa: E402

O, TK, FR = I.O, I.TK, I.FR
MENUS = ('Файл', 'Правка', 'Канал', 'Справка')


def cell_a():
    b, cx, cy, cw, ch = I.base('не подключено', [('srv', 'сервер')], 0)
    I.talk(b, cx + 170, cy + 10, cw - 180, ch - 56, [])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, 'Сообщение', 'disabled', placeholder=True)
    aw, ah = 400, 336
    ax, ay = O.dialog(b, 'Подключение', aw, ah)
    rows = [('Сервер:', 'irc.karabas.uk'), ('Порт:', '6667'), ('Ник:', 'zxbit'), ('Пароль:', '•••••••••'),
            ('Каналы:', '#karabas #malvina #zx')]
    for k, (a, v) in enumerate(rows):
        TK.label(b, ax + 16, ay + 30 + 36 * k, a)
        TK.field(b, ax + 110, ay + 13 + 36 * k, 80 if a == 'Порт:' else aw - 128, v, 'focus' if k == 3 else 'normal')
    TK.check(b, ax + 110, ay + 198, 'TLS (порт 6697; начало небыстрое)', False)
    TK.check(b, ax + 110, ay + 222, 'Запомнить (и пароль)', True)
    FR.text(b, I.R, 12, ax + 16, ay + 262, 'Нет ника? Регистрация: https://irc.karabas.uk/', I.DIM)
    TK.button(b, ax - 1 + aw - 14 - 120, ay - 25 + ah - 40, 120, 'Подключить', 'normal', True, default=True)
    TK.button(b, ax - 1 + aw - 14 - 120 - 10 - 100, ay - 25 + ah - 40, 100, 'Отмена', 'normal', True)
    O.topbar(b, 'Чат IRC', MENUS)
    return b


def cell_b():
    b, cx, cy, cw, ch = I.base('#karabas', [('srv', 'irc.karabas.uk'), ('chan', 'karabas'), ('chan', 'malvina')], 1, {2: 3})
    tw = cw - 180 - 130
    I.talk(b, cx + 170, cy + 10, tw, ch - 56, I.chan_lines())
    I.nicks(b, cx + 170 + tw + 8, cy + 10, 122, ch - 56, ['@andyk', 'malvina', 'retro_vlad', 'zxbit'])
    TK.field(b, cx + 170, cy + ch - 36, cw - 180, '', 'normal')
    mx = O.topbar(b, 'Чат IRC', MENUS, open_menu='Канал')
    O.menu(b, mx, 24, [('Войти…', 'Ctrl+J', 'normal'), ('Выйти', '', 'normal'), ('Тема…', '', 'normal'),
                       ('Закрыть разговор', 'Ctrl+W', 'normal'), None, ('irc.karabas.uk:', '', 'disabled'),
                       ('#karabas', '', 'checked'), ('#malvina', '', 'checked'), ('#zx', '', 'hover')])
    return b


def main():
    O.sheet('О43, эскиз: «Чат IRC» и irc.karabas.uk (800×600, 1:1)',
            [('A: «Подключение»: новое поле «Пароль», подсказка о регистрации; сервер по умолчанию — irc.karabas.uk', cell_a()),
             ('B: «Канал»: постоянные каналы irc.karabas.uk; галочка — вы уже в нём', cell_b())],
            ['Канал в меню: подключены к irc.karabas.uk — войти (уже в нём — показать); нет — «Подключение» с готовыми сервером, портом 6667 и каналом.',
             'Пароль: только сам пароль, «ник:пароль» программа отправит сама. Пусто — без пароля, как раньше (Libera и другие).',
             '«Запомнить» хранит пароль в irc.cfg на карте открытым текстом. Неверный пароль: сказать об этом и не переподключаться каждые 30 с.',
             'Кто уже пользуется программой: его сервер и ник из irc.cfg остаются.'],
            'o43-irc.png')


if __name__ == '__main__':
    main()
