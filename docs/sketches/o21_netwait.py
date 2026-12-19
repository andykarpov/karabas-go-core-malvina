#!/usr/bin/env python3
"""О21.10: the net games' waits made visible (the user, 2026-12-19: a game made over the net shows nothing for long, then the
code pops up). The windows are those of o21_games.py (D, E), opened AT ONCE, with the steps and a moving bar in them.
-> o21-netwait.png"""
import numpy as np
import o21_games as S
from o21_games import TK, FR, DK, OD, R, B, TXT, DIM, ACC, ACC_L, PAGE, LINE, WHITE, HIT, GREEN, MENUS

BAR = (222, 228, 238)


def win(b, x, y, w, h, title, act=True):
    FR.shadow(b, (x, y, w, h))
    FR.window(b, DK.STB, x, y, w, h, title, act, buttons=('close',))
    TK.rect(b, x + 1, y + 25, w - 2, h - 26, PAGE)


def bar(b, x, y, w, at):
    """no share is known: a piece runs from side to side"""
    TK.rect(b, x, y, w, 6, BAR)
    n = w // 4
    TK.rect(b, x + int((w - n) * at), y, n, 6, ACC)


def spin(b, x, y):
    for k in range(8):
        a = k * np.pi / 4
        col = tuple(int(v) for v in np.array(ACC) * (k + 1) / 8 + np.array(PAGE) * (7 - k) / 8)
        TK.rect(b, x + 7 + int(6 * np.cos(a)) - 1, y + int(6 * np.sin(a)) - 1, 3, 3, col)


def step(b, x, y, how, t):
    if how == 'done':
        for k in range(4):
            TK.rect(b, x + 2 + k, y - 5 + k, 2, 2, GREEN)
        for k in range(7):
            TK.rect(b, x + 5 + k, y - 2 - k, 2, 2, GREEN)
    elif how == 'now':
        spin(b, x, y - 4)
    elif how == 'bad':
        for k in range(8):
            TK.rect(b, x + 3 + k, y - 8 + k, 2, 2, HIT)
            TK.rect(b, x + 10 - k, y - 8 + k, 2, 2, HIT)
    else:
        TK.rect(b, x + 6, y - 5, 3, 3, (180, 186, 196))
    FR.text(b, R, 13, x + 24, y, t, {'later': DIM, 'bad': HIT}.get(how, TXT))


def invite(b, x, y, how, act=True):
    w, h = 420, 280
    win(b, x, y, w, h, 'Пригласить по сети', act)
    X = x + 20
    if how == 'ready':
        TK.label(b, X, y + 56, 'Партия создана на karabas.uk. Код партии:')
        S.code_box(b, X, y + 70, 'K7Q-42M')
        TK.button(b, X + 230, y + 83, 140, 'Копировать', 'normal', False)
        TK.label(b, X, y + 150, 'Передайте код сопернику: он выбирает')
        TK.label(b, X, y + 168, '«Игра → Войти по коду» на своей Malvina.')
        FR.text(b, R, 12, X, y + 192, 'Партия ждёт его 7 дней; ходы — хоть раз в день.', DIM)
        spin(b, X, y + 226)
        TK.label(b, X + 26, y + 231, 'Ждём соперника…')
        TK.button(b, x + w - 220, y + h - 40, 100, 'Отменить', 'normal', False)
        TK.button(b, x + w - 112, y + h - 40, 96, 'Ждать', 'normal', False, default=True)
        return
    TK.label(b, X, y + 56, 'Партия не создана' if how == 'bad' else 'Создаём партию на karabas.uk…')
    TK.rect(b, X, y + 70, 210, 52, (246, 248, 252))
    TK.frame(b, X, y + 70, 210, 52, ACC_L, cut=True)
    FR.text(b, R, 12, X + 14, y + 91, 'здесь будет код партии', DIM)
    if how != 'bad':
        bar(b, X + 14, y + 102, 182, .25 if how == 'one' else .8)
    TK.button(b, X + 230, y + 83, 140, 'Копировать', 'disabled', False)
    step(b, X, y + 156, {'one': 'now', 'two': 'done', 'bad': 'bad'}[how], 'Связь с сервером' if how != 'bad' else 'Нет ответа от karabas.uk')
    step(b, X, y + 178, {'one': 'later', 'two': 'now', 'bad': 'later'}[how], 'Новая партия и её код')
    FR.text(b, R, 12, X, y + 206, {'one': 'Обычно это несколько секунд.', 'two': 'Сервер отвечает дольше обычного — 9 с…', 'bad': 'Проверьте сеть: «Настройки → Сеть».'}[how], DIM)
    if how == 'bad':
        TK.button(b, x + w - 220, y + h - 40, 96, 'Отмена', 'normal', False)
        TK.button(b, x + w - 116, y + h - 40, 100, 'Повторить', 'normal', False, default=True)
    else:
        TK.button(b, x + w - 112, y + h - 40, 96, 'Отмена', 'normal', False)


def join(b, x, y, how, act=True):
    w, h = 400, 190
    win(b, x, y, w, h, 'Войти по коду', act)
    TK.label(b, x + 20, y + 56, 'Код партии от друга:')
    TK.field(b, x + 20, y + 66, 200, 'M3X-9TA' if how != 'hello' else 'M3', 'focus' if how == 'hello' else 'normal')
    if how == 'hello':
        spin(b, x + 20, y + 108)
        FR.text(b, R, 12, x + 44, y + 112, 'Связь с karabas.uk… код можно вводить', DIM)
    elif how == 'peek':
        spin(b, x + 20, y + 108)
        FR.text(b, R, 12, x + 44, y + 112, 'Ищем партию M3X-9TA…', DIM)
    else:
        FR.text(b, R, 12, x + 20, y + 108, 'Дурак, подкидной, 36 карт · пригласил Петя', GREEN)
        spin(b, x + 20, y + 126)
        FR.text(b, R, 12, x + 44, y + 130, 'Входим в партию…', DIM)
    TK.button(b, x + w - 214, y + h - 40, 96, 'Отмена', 'normal', False)
    TK.button(b, x + w - 110, y + h - 40, 96, 'Войти', 'disabled', False)


def cell_a():
    b = S.desk_for('Дурак', ['files', 'term', 'durak'])
    invite(b, 30, 36, 'one', False)
    invite(b, 350, 270, 'two')
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_b():
    b = S.desk_for('Дурак', ['files', 'term', 'durak'])
    invite(b, 30, 36, 'ready', False)
    invite(b, 350, 270, 'bad')
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_c():
    b = S.desk_for('Дурак', ['files', 'term', 'durak'])
    join(b, 40, 36, 'hello', False)
    join(b, 200, 190, 'peek', False)
    join(b, 360, 350, 'enter')
    OD.topbar(b, 'Дурак', MENUS)
    return b


def cell_d():
    b = S.desk_for('Морской бой', ['files', 'term', 'ships'])
    cx, cy, cw, ch = OD.win(b, 60, 50, 680, 420, 'Мои партии', True, ('close',))
    TK.label(b, cx + 16, cy + 26, 'Сетевые партии всех игр · karabas.uk')
    TK.button(b, cx + cw - 116, cy + 8, 100, 'Обновить', 'disabled', False)
    ty = cy + 44
    TK.rect(b, cx + 10, ty, cw - 20, 24, (236, 238, 242))
    for (t, ox) in (('Игра', 16), ('Соперник', 190), ('Состояние', 310), ('Последний ход', 470), ('Код', 590)):
        FR.text(b, B, 12, cx + ox, ty + 16, t, TXT)
    TK.frame(b, cx + 10, ty, cw - 20, ch - 44 - 78, LINE, cut=False)
    FR.text(b, R, 13, cx + cw // 2 - 62, ty + 130, 'Загружаем список…', DIM)
    bar(b, cx + cw // 2 - 91, ty + 144, 182, .4)
    by = cy + ch - 46
    TK.button(b, cx + 16, by, 150, 'Войти по коду…', 'normal', False)
    TK.button(b, cx + 176, by, 140, 'Убрать из списка', 'disabled', False)
    TK.button(b, cx + cw - 116, by, 100, 'Открыть', 'disabled', False)
    OD.topbar(b, 'Морской бой', MENUS)
    return b


def main():
    OD.sheet('О21.10: сеть не молчит — окно сразу, ход дела виден (все восемь игр, 800×600, 1:1)',
             [('A: «Играть» → окно сразу: связь с сервером; затем создаётся партия', cell_a()),
              ('B: то же окно с кодом; справа внизу — нет ответа: «Повторить»', cell_b()),
              ('C: «Войти по коду»: связь, поиск партии, вход', cell_c()),
              ('D: «Мои партии»: окно сразу, список загружается', cell_d())],
             ['Окно открывается сразу после «Играть» / «Пригласить по сети…» / «Реванш», код появляется в нём же, на своём месте.',
              'Полоска бежит из стороны в сторону: доля не известна. Шаги — настоящие запросы: галочка — когда ответ пришёл.',
              'Дольше 5 с — вместо «Обычно это несколько секунд» идут секунды. «Отмена» и Esc работают на любом шаге;',
              '    партия, которую сервер успел создать, после отмены удаляется.',
              'Нет ответа — в том же окне, «Повторить» начинает с того же шага (раньше — отдельное сообщение).',
              'Уже стоящая на столе партия с компьютером закрывается только когда код получен: отмена её не теряет.'],
             'o21-netwait.png')


if __name__ == '__main__':
    main()
