#!/usr/bin/env python3
"""О72 (proposed): a Telegram client through the gateway on a PC (tools/gate): no gateway yet, a private chat, a group with a picture, a reply
and a file, the gateway's own page where one signs in. Writes o72-telegram.png."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O   # noqa: E402

TK, FR, R, B = O.TK, O.FR, O.R, O.B
TXT, ACC, WHITE, OFF = O.TXT, O.ACC, O.WHITE, O.OFF
DIM, LINE = (96, 104, 116), (214, 218, 224)
GREEN, RED = (40, 130, 80), (180, 52, 44)
PAPER, MINE, TICK = (233, 237, 243), (214, 230, 250), (52, 110, 190)
NAME, MENUS = 'Телега', ('Файл', 'Правка', 'Чат', 'Справка')
W, ST = 214, 24                                             # the list of chats, the status line
TINT = [(196, 92, 70), (64, 130, 96), (70, 108, 176), (160, 104, 40), (128, 84, 160), (50, 130, 140)]
CHATS = [('Избранное', 'список покупок', '09:12', 0, 2), ('Алиса', 'Спасибо, вечером посмотрю', '14:31', 0, 0), ('Клуб ретромашин', 'Борис: фото платы', '14:28', 12, 1),
         ('Борис', 'Вы: договорились', '13:05', 0, 3), ('Новости железа', 'Вышла новая ревизия…', '12:40', 3, 4), ('Дача', 'Вера: Стикер', 'вчера', 0, 5),
         ('Виктор', 'Голосовое, 0:14', 'вчера', 1, 1)]


def clip(font, px, s, w):
    if FR.width(font, px, s) <= w:
        return s
    while s and FR.width(font, px, s + '…') > w:
        s = s[:-1]
    return s.rstrip() + '…'


def wrap(s, w, px=13):
    out, ln = [], ''
    for word in s.split(' '):
        t = (ln + ' ' + word).strip()
        if FR.width(R, px, t) > w and ln:
            out.append(ln)
            t = word
        ln = t
    return out + [ln]


def ticks(b, x, y, two):
    for o in ((0, 4) if two else (0,)):
        for k in range(3):
            TK.rect(b, x + o + k, y - 3 + k, 1, 2, TICK)
        for k in range(5):
            TK.rect(b, x + o + 3 + k, y - 2 - k, 1, 2, TICK)


def base(title, sel, status, chats=CHATS):
    b = O.desk(prog=NAME, menus=MENUS)
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 16, 36, 768, 516, NAME + (' — ' + title if title else ''), True)
    TK.rect(b, cx, cy, W, ch - ST, O.SIDE)
    if chats:
        TK.field(b, cx + 8, cy + 8, W - 16, 'Найти чат', 'normal', placeholder=True)
    for k, (name, last, when, new, tint) in enumerate(chats):
        y = cy + 40 + 44 * k
        on = k == sel
        if on:
            TK.rect(b, cx + 4, y, W - 9, 42, ACC)
        TK.rect(b, cx + 10, y + 6, 30, 30, TINT[tint])
        FR.text(b, B, 15, cx + 25 - FR.width(B, 15, name[0]) // 2, y + 26, name[0], WHITE)
        ww = FR.width(R, 11, when)
        FR.text(b, R, 11, cx + W - 12 - ww, y + 16, when, WHITE if on else OFF)
        FR.text(b, B, 13, cx + 48, y + 17, clip(B, 13, name, W - 68 - ww), WHITE if on else TXT)
        n = str(new)
        nw = FR.width(B, 11, n) + 10 if new else 0
        if new:
            TK.rect(b, cx + W - 12 - nw, y + 22, nw, 15, (214, 90, 40))
            FR.text(b, B, 11, cx + W - 7 - nw, y + 34, n, WHITE)
        FR.text(b, R, 12, cx + 48, y + 34, clip(R, 12, last, W - 66 - nw), WHITE if on else DIM)
    TK.rect(b, cx + W - 1, cy, 1, ch - ST, (210, 214, 220))
    TK.rect(b, cx, cy + ch - ST, cw, 1, (210, 214, 220))
    dot, text, right = status
    TK.rect(b, cx + 12, cy + ch - 15, 7, 7, dot)
    FR.text(b, R, 12, cx + 26, cy + ch - 7, text, DIM)
    FR.text(b, R, 12, cx + cw - 12 - FR.width(R, 12, right), cy + ch - 7, right, DIM)
    return b, cx, cy, cw, ch - ST


def scene(b, x, y, w, h):                                   # the made-up photo: a board on a desk
    for k in range(h):
        TK.rect(b, x, y + k, w, 1, (150 - k // 3, 120 - k // 4, 92 - k // 5))
    TK.rect(b, x + 26, y + 18, w - 52, h - 36, (28, 96, 66))
    for a, c, e, f in ((40, 30, 44, 44), (100, 28, 30, 16), (100, 54, 30, 16), (146, 30, 20, 40)):
        TK.rect(b, x + a, y + c, e, f, (30, 32, 38))
    for k in range(16):
        TK.rect(b, x + 34 + 9 * k, y + h - 24, 5, 5, (212, 180, 90))


def talk(b, cx, cy, cw, ch, who, sub, items, field, state='focus'):
    x, w = cx + W, cw - W
    TK.rect(b, x, cy, w, 40, WHITE)
    FR.text(b, B, 14, x + 14, cy + 18, who, TXT)
    FR.text(b, R, 11, x + 14, cy + 33, sub, DIM)
    TK.rect(b, x, cy + 40, w, ch - 40 - 44, PAPER)
    TK.rect(b, x, cy + 40, w, 1, LINE)
    y = cy + 50
    for it in items:
        if isinstance(it, str):                             # a day, "new messages"
            ww = FR.width(R, 11, it)
            FR.text(b, R, 11, x + (w - ww) // 2, y + 12, it, DIM)
            y += 22
            continue
        mine, name, tint, reply, body, when, read = it
        pic = body == 'pic'
        file = isinstance(body, tuple)
        lines = [] if pic or file else wrap(body, 330)
        tw = 200 if pic else 210 if file else max(FR.width(R, 13, s) for s in lines)
        if name:
            tw = max(tw, FR.width(B, 12, name))
        if reply:
            tw = max(tw, 12 + FR.width(R, 12, reply[1]), 12 + FR.width(B, 12, reply[0]))
        foot = FR.width(R, 11, when) + (16 if mine else 0) + 10
        one = len(lines) == 1 or file
        if one:
            tw = max(tw, (FR.width(R, 13, lines[0]) if lines else 150) + foot)
        h = 10 + (16 if name else 0) + (32 if reply else 0) + (116 if pic else 34 if file else 17 * len(lines)) + (0 if one else 13)
        bw = tw + 20
        bx = x + w - 12 - bw if mine else x + 12
        TK.rect(b, bx, y, bw, h, MINE if mine else WHITE)
        TK.frame(b, bx, y, bw, h, (190, 208, 232) if mine else LINE)
        yy = y + 5
        if name:
            FR.text(b, B, 12, bx + 10, yy + 12, name, TINT[tint])
            yy += 16
        if reply:
            TK.rect(b, bx + 10, yy + 2, 2, 27, TICK)
            FR.text(b, B, 12, bx + 18, yy + 13, reply[0], TICK)
            FR.text(b, R, 12, bx + 18, yy + 27, reply[1], DIM)
            yy += 32
        if pic:
            scene(b, bx + 10, yy + 2, 200, 112)
            yy += 116
        elif file:
            TK.rect(b, bx + 10, yy + 3, 26, 28, TINT[2])
            FR.text(b, B, 11, bx + 14, yy + 21, 'ZIP', WHITE)
            FR.text(b, B, 12, bx + 44, yy + 14, body[0], TXT)
            FR.text(b, R, 11, bx + 44, yy + 29, body[1], DIM)
            yy += 34
        for s in lines:
            FR.text(b, R, 13, bx + 10, yy + 13, s, TXT)
            yy += 17
        FR.text(b, R, 11, bx + bw - 10 - (16 if mine else 0) - FR.width(R, 11, when), y + h - 6, when, OFF)
        if mine:
            ticks(b, bx + bw - 21, y + h - 8, read)
        y += h + 6
    TK.button(b, x + 10, cy + ch - 34, 34, '+', 'normal', False)
    TK.field(b, x + 50, cy + ch - 34, w - 50 - 116, field, state, placeholder=not field)
    TK.button(b, x + w - 106, cy + ch - 34, 96, 'Отправить', 'normal' if field else 'disabled', True, default=bool(field))


UP = (GREEN, 'Шлюз 192.168.1.5: на связи', 'непрочитанных: 16')


def cell_a():
    b, cx, cy, cw, ch = base('', -1, (RED, 'Шлюз не подключён', ''), [])
    x, w = cx + W, cw - W
    FR.text(b, R, 12, cx + 14, cy + 26, 'Здесь будут чаты', OFF)
    FR.text(b, B, 15, x + 40, cy + 70, 'Подключите шлюз', TXT)
    for k, s in enumerate(('1.  Запустите шлюз «Норки» на компьютере и откройте его страницу.',
                           '2.  Войдите там в Telegram: номер, код, пароль.',
                           '3.  Шлюз покажет код для Malvina. Введите его здесь, один раз.')):
        FR.text(b, R, 13, x + 40, cy + 102 + 24 * k, s, TXT)
    FR.text(b, R, 13, x + 40, cy + 200, 'Адрес шлюза:', TXT)
    TK.field(b, x + 160, cy + 184, 180, '192.168.1.5', 'normal')
    FR.text(b, R, 13, x + 40, cy + 234, 'Код:', TXT)
    TK.field(b, x + 160, cy + 218, 110, '4821 0937', 'focus')
    TK.button(b, x + 160, cy + 258, 130, 'Подключить', 'normal', True, default=True)
    for k, s in enumerate(('Номер телефона и пароль на Malvina не вводятся и сюда не приходят.',
                           'Сообщения идут от шлюза открытым текстом: только в своей домашней сети.')):
        FR.text(b, R, 12, x + 40, cy + 318 + 20 * k, s, DIM)
    O.topbar(b, NAME, MENUS)
    return b


def cell_b():
    b, cx, cy, cw, ch = base('Алиса', 1, UP)
    talk(b, cx, cy, cw, ch, 'Алиса', 'была 5 минут назад',
         ['сегодня',
          (0, None, 0, None, 'Привет! Ты пишешь с той самой машины?', '14:20', 0),
          (1, None, 0, None, 'Да, 68000 и своя система', '14:22', 1),
          (0, None, 0, None, 'Ничего себе. А картинки она показывает? И можно ли с неё отправить файл, если он лежит на карте?', '14:25', 0),
          (1, None, 0, ('Алиса', 'А картинки она показывает?'), 'Показывает, и файл отправить можно', '14:27', 1),
          (0, None, 0, None, 'Спасибо, вечером посмотрю', '14:31', 0),
          (1, None, 0, None, 'Хорошо', '14:32', 0)], 'до вечера')
    O.topbar(b, NAME, MENUS)
    return b


def cell_c():
    b, cx, cy, cw, ch = base('Клуб ретромашин', 2, UP)
    talk(b, cx, cy, cw, ch, 'Клуб ретромашин', 'группа, участников: 148',
         [(0, 'Вера', 5, None, 'Кто собирал новую ревизию?', '14:12', 0),
          'новые сообщения',
          (0, 'Борис', 3, ('Вера', 'Кто собирал новую ревизию?'), 'Я, вот она', '14:27', 0),
          (0, 'Борис', 3, None, 'pic', '14:28', 0),
          (0, 'Борис', 3, None, ('gerbers.zip', '412 КБ, скачать на SD2'), '14:28', 0)], '', 'normal')
    O.topbar(b, NAME, MENUS)
    return b


def cell_d():                                               # not Malvina: the gateway's page in the PC's browser
    b = O.desk(prog=NAME, menus=MENUS)
    TK.rect(b, 0, 0, 800, 600, (222, 226, 232))
    TK.rect(b, 40, 30, 720, 540, WHITE)
    TK.frame(b, 40, 30, 720, 540, (186, 192, 202))
    TK.rect(b, 41, 31, 718, 34, (240, 242, 246))
    TK.rect(b, 120, 37, 500, 22, WHITE)
    TK.frame(b, 120, 37, 500, 22, LINE)
    FR.text(b, R, 13, 130, 53, 'http://127.0.0.1:8059', DIM)
    FR.text(b, B, 20, 80, 108, 'Шлюз Malvina', TXT)
    FR.text(b, R, 13, 80, 132, 'Работает. Адрес для Malvina: 192.168.1.5', DIM)
    TK.rect(b, 80, 150, 640, 1, LINE)
    FR.text(b, B, 16, 80, 182, 'Telegram', TXT)
    FR.text(b, R, 12, 80, 202, 'Неофициальный клиент: программа Malvina пользуется API Telegram.', DIM)
    y = 222
    for lab, v, note in (('api_id, api_hash', '1234567, ••••••••', 'свои, с my.telegram.org; один раз'), ('Номер телефона', '+48 ••• ••• •12', ''),
                         ('Код из Telegram', '• • • • •', 'приходит в другой ваш Telegram'), ('Пароль', '••••••••', 'если включён облачный пароль')):
        FR.text(b, R, 13, 80, y + 17, lab, TXT)
        TK.field(b, 220, y, 200, v, 'normal')
        FR.text(b, R, 12, 432, y + 17, note, DIM)
        y += 34
    TK.rect(b, 80, y + 10, 640, 1, LINE)
    TK.rect(b, 80, y + 32, 9, 9, GREEN)
    FR.text(b, B, 14, 98, y + 42, 'Вход выполнен', TXT)
    FR.text(b, R, 13, 80, y + 74, 'Код для Malvina:', TXT)
    FR.text(b, B, 22, 220, y + 79, '4821 0937', ACC)
    FR.text(b, R, 12, 360, y + 74, 'действует 5 минут, на одну машину', DIM)
    TK.button(b, 80, y + 98, 140, 'Новый код', 'normal', False)
    TK.button(b, 232, y + 98, 170, 'Отключить Malvina', 'normal', False)
    TK.button(b, 414, y + 98, 170, 'Выйти из Telegram', 'normal', False)
    FR.text(b, R, 12, 80, y + 152, 'Страница открывается только на этом компьютере. Сеанс хранится здесь же, в папке шлюза.', DIM)
    return b


def icon(n=48, s=8):                                       # a cart with a letter: «Телега», nothing of Telegram's own sign
    from PIL import Image, ImageDraw
    im = Image.new('RGBA', (48 * s, 48 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    q = lambda *a: tuple(v * s for v in a)
    wood, dark, iron = (176, 118, 62), (104, 66, 32), (70, 74, 84)
    d.rounded_rectangle(q(11, 5, 39, 24), 2 * s, fill=(60, 84, 130))
    d.rounded_rectangle(q(12.5, 6.5, 37.5, 22.5), 1 * s, fill=(244, 246, 250))
    d.line(q(13, 7.5, 25, 16.5, 37, 7.5), fill=(60, 84, 130), width=int(1.6 * s))
    d.polygon(q(4, 21, 45, 21, 41, 34, 8, 34), fill=dark)
    d.polygon(q(6, 22.5, 43, 22.5, 39.8, 32.5, 9.2, 32.5), fill=wood)
    d.line(q(7.5, 27.5, 41.5, 27.5), fill=dark, width=int(1.2 * s))
    for x in (15, 34):
        d.ellipse(q(x - 8, 28, x + 8, 44), fill=iron)
        d.ellipse(q(x - 5.8, 30.2, x + 5.8, 41.8), fill=(226, 206, 176))
        for a, b in ((0, 6), (6, 0), (4.2, 4.2), (4.2, -4.2)):
            d.line(q(x - a, 36 - b, x + a, 36 + b), fill=dark, width=int(1.3 * s))
        d.ellipse(q(x - 2, 34, x + 2, 38), fill=iron)
    return im.resize((n, n), Image.LANCZOS)


if __name__ == '__main__':
    if '--icon' in sys.argv:
        icon().save(sys.argv[sys.argv.index('--icon') + 1])
        sys.exit()
    O.sheet('О72, эскиз: клиент Telegram через шлюз на ПК (800×600, 1:1); «Телега»',
            [('A: шлюз ещё не подключён', cell_a()),
             ('B: личный чат: одна галочка — отправлено, две — прочитано', cell_b()),
             ('C: группа: ответ, фото, файл', cell_c()),
             ('D: страница шлюза в браузере ПК: вход и код для Malvina', cell_d())],
            ['Первая версия: чаты, группы и каналы, история, отправка текста и файла с SD2 (кнопка «+»), ответ, фото, скачивание файлов, поиск чата.',
             'Стикер, голосовое, видео, опрос — строкой: «Стикер», «Голосовое, 0:14». Эмодзи — рисунком из шлюза или словом.',
             'Не входит: звонки, секретные чаты, реакции, правка и удаление сообщений, создание групп.',
             'Фото — уменьшенное; щелчок открывает его в «Просмотре». Имена и сообщения на эскизе выдуманы.'],
            'o72-telegram.png')
