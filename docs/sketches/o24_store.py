#!/usr/bin/env python3
"""О24 sketch for approval: «Каталог программ» (install, update, remove), in the approved look (o6_desk.py):
    python3 docs/sketches/o24_store.py  ->  docs/sketches/o24-store.png"""
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import b15_monitor as M  # noqa: E402  (its helpers: rtext, the text filter)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402
import o4_desk as DK     # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.PAGE, TK.LINE
WHITE, DIM, GREEN, AMBER = (255, 255, 255), (100, 106, 116), (40, 140, 70), (190, 110, 20)
SEL_D = (214, 224, 240)
MENUS = ('Файл', 'Программа', 'Вид', 'Справка')
NAME = 'Каталог программ'
WX, WY, WW, WH = 70, 40, 620, 500
APPS = os.path.join(HERE, '../../sdk/apps')
GAME = os.path.join(HERE, '../../sdk/ext/malvina-workshop')
rtext = M.rtext


def store_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    OL = (20, 24, 30, 255)
    arrow = lambda x, y, c: (d.rectangle(P(x - 2, y - 7, x + 2, y), fill=c), d.polygon(P(x - 6, y - 1, x + 6, y - 1, x, y + 6), fill=c))
    if var == 'A':      # a box, an arrow into it
        d.polygon(P(4, 15, 16, 19, 28, 15, 28, 26, 16, 30, 4, 26), fill=(226, 178, 104, 255), outline=OL, width=int(1.2 * S))
        d.line(P(16, 19, 16, 30), fill=OL, width=S)
        arrow(16, 9, (60, 120, 220, 255))
    elif var == 'B':    # a shopping bag with the flower
        d.arc(P(10, 2, 22, 18), 180, 360, fill=OL, width=int(1.8 * S))
        d.rounded_rectangle(P(4, 10, 28, 29), radius=2 * S, fill=(70, 102, 156, 255), outline=OL, width=int(1.2 * S))
        fl = DK.small(DK.icon('logo'), 14 * S)
        im.alpha_composite(fl.convert('RGBA'), (9 * S, 13 * S))
    else:               # shelves of little programs
        d.rounded_rectangle(P(3, 4, 29, 29), radius=3 * S, fill=(250, 250, 252, 255), outline=OL, width=int(1.2 * S))
        for k, c in enumerate(((230, 110, 90), (240, 200, 90), (110, 190, 120), (70, 102, 156), (150, 120, 190), None)):
            x, y = 6 + 7 * (k % 3), 8 + 10 * (k // 3)
            if c:
                d.rounded_rectangle(P(x, y, x + 6, y + 6), radius=S, fill=c + (255,))
            else:
                d.line(P(x + 3, y, x + 3, y + 6), fill=ACC + (255,), width=int(1.4 * S))
                d.line(P(x, y + 3, x + 6, y + 3), fill=ACC + (255,), width=int(1.4 * S))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


_prev = OD.prog_icon


def _pi(kind, n):
    return store_icon('A', n) if kind == 'store' else _prev(kind, n)


OD.prog_icon = _pi


def app_icon(kind, n):
    for p in (os.path.join(APPS, kind, 'icon.png'), os.path.join(GAME, 'art/icon.png'), os.path.join(GAME, 'icon.png')):
        if os.path.exists(p):
            return DS.to4444(Image.open(p).convert('RGBA').resize((n, n), Image.LANCZOS))
    return OD.prog_icon(kind, n)


# icon, name, what, version here / there, size KB, state: have / new / upd / busy / sd2
ITEMS = [
    ('workshop', 'Мастерская Мальвины', 'Игра: цепные реакции и свои уровни', '1.1', 410, 'new'),
    ('paint', 'Рисовалка', 'Рисунки PNG и BMP, кисти, заливка, текст', '1.4', 64, 'upd'),
    ('chess', 'Шахматы', 'Против компьютера, вдвоём и по сети', '1.2', 101, 'have'),
    ('irc', 'Чат IRC', 'Каналы irc.karabas.uk и других серверов', '1.1', 45, 'upd'),
    ('audius', 'Audius', 'Музыка из сети, нужен ZiFi32', '1.0', 61, 'have'),
    ('nardy', 'Длинные нарды', 'Против компьютера и по сети', '1.0', 91, 'have'),
]


def size(k):
    return '%d КБ' % k if k < 1000 else ('%.1f МБ' % (k / 1024)).replace('.', ',')


def base(page, n_upd=2, width=None):
    b = OD.desk(NAME, MENUS, sd2=True)
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['files', 'store'])
    cx, cy, cw, ch = OD.win(b, WX, WY, WW, WH, NAME, True)
    TK.tabs(b, cx + 10, cy + 10, ['Каталог', 'Обновления' + (' (%d)' % n_upd if n_upd else ''), 'Установлено'], page, False, w=cw - 20)
    return b, (cx, cy + 46, cw, ch - 46)


def finish(b, note=True):
    OD.topbar(b, NAME, MENUS)
    if note:
        badge(b)


def badge(b, lit=False):           # NEW: the sign of updates in the top bar, left of the language
    x = 800 - 88 - 30
    if lit:
        TK.rect(b, x - 6, 0, 28, 23, ACC)
    c = WHITE if lit else (40, 110, 200)
    for k, w in enumerate((2, 2, 2, 2, 2, 10, 8, 6, 4, 2)):
        TK.rect(b, x + 8 - w // 2, 5 + k, w, 1, c)
    TK.rect(b, x + 1, 17, 14, 2, c)


def state(b, rx, y, st, ver, sel):
    s, c, f = {'have': ('установлена', DIM, R), 'new': ('', DIM, R), 'upd': ('есть обновление', AMBER, B),
               'busy': ('ставится…', ACC, B)}[st]
    rtext(b, f, 12, rx, y, s, c)


def rows(b, x, y, w, h, items, sel, rh=44):
    TK.rect(b, x, y, w, h, WHITE)
    for k, (ic, n, what, ver, kb, st) in enumerate(items):
        yy = y + 1 + k * rh
        if yy + rh > y + h:
            break
        if k == sel:
            TK.rect(b, x + 1, yy, w - 16, rh, SEL_D)
            TK.rect(b, x + 1, yy, 3, rh, ACC)
        DS.put(b, app_icon(ic, 32), x + 12, yy + 6)
        TK.label(b, x + 54, yy + 18, n, TXT, B)
        FR.text(b, R, 12, x + 54, yy + 35, what, DIM)
        state(b, x + w - 26, yy + 18, st, ver, k == sel)
        rtext(b, R, 12, x + w - 26, yy + 35, 'версия %s · %s' % (ver, size(kb)), DIM)
        TK.rect(b, x + 8, yy + rh - 1, w - 30, 1, (232, 234, 238))
    TK.scrollbar(b, x + w - 15, y + 1, h - 2, 2, h - 120, True)
    TK.frame(b, x, y, w, h, LINE, cut=False)


def cell_a():
    b, (x, y, w, h) = base(0)
    TK.field(b, x + 10, y + 4, 250, 'Найти', 'normal', True)
    OD.drop(b, x + w - 10 - 150, y + 4, 150, 'Все разделы')
    rows(b, x + 10, y + 38, w - 20, 224, ITEMS, 0)
    py = y + 272
    DS.put(b, app_icon('workshop', 48), x + 12, py + 4)
    TK.label(b, x + 72, py + 16, 'Мастерская Мальвины 1.1', TXT, B)
    FR.text(b, R, 12, x + 72, py + 34, 'Головоломка: расставьте детали так, чтобы цепочка дошла до конца.', TXT)
    FR.text(b, R, 12, x + 72, py + 51, 'Есть редактор уровней. Автор Andy Karpov, GPL 3.0.', TXT)
    FR.text(b, R, 12, x + 72, py + 74, 'Займёт 410 КБ на SD2', DIM)
    TK.button(b, x + w - 10 - 120, py + 92, 120, 'Установить', 'normal', False, default=True)
    OD.status(b, x, y + h - 24, w, 'В каталоге 6 программ · проверено сегодня в 17:40 · на SD2 свободно 5,3 ГБ')
    finish(b)
    return b


def cell_b():
    b, (x, y, w, h) = base(1)
    it = [ITEMS[1], ITEMS[3]]
    TK.label(b, x + 12, y + 22, 'Обновлений: 2, всего 109 КБ', TXT, B)
    TK.button(b, x + w - 10 - 130, y + 4, 130, 'Обновить всё', 'normal', False, default=True)
    X, Y, WD, HH = x + 10, y + 38, w - 20, 224
    rows(b, X, Y, WD, HH, it, 0)
    for k, (old, new) in enumerate((('1.3', '1.4'), ('1.0', '1.1'))):   # old -> new in place of the state
        yy = Y + 1 + k * 44
        TK.rect(b, X + WD - 190, yy + 4, 170, 36, SEL_D if k == 0 else WHITE)
        rtext(b, B, 12, X + WD - 26, yy + 18, '%s → %s' % (old, new), TXT)
        rtext(b, R, 12, X + WD - 26, yy + 35, size(it[k][4]), DIM)
    py = y + 272
    TK.label(b, x + 12, py + 16, 'Что нового в «Рисовалке» 1.4', TXT, B)
    for k, s in enumerate(('• заливка не выходит за край выделения', '• «Сохранить как» помнит последнюю папку')):
        FR.text(b, R, 12, x + 12, py + 36 + 17 * k, s, TXT)
    TK.button(b, x + w - 10 - 120, py + 92, 120, 'Обновить', 'normal', False)
    TK.check(b, x + 12, py + 98, 'Проверять раз в сутки', True)
    OD.status(b, x, y + h - 24, w, 'Проверено сегодня в 17:40 · само ничего не ставится')
    finish(b)
    return b


def cell_c():
    b, (x, y, w, h) = base(0)
    TK.field(b, x + 10, y + 4, 250, 'Найти', 'normal', True)
    OD.drop(b, x + w - 10 - 150, y + 4, 150, 'Все разделы')
    it = [ITEMS[0][:5] + ('busy',)] + ITEMS[1:]
    rows(b, x + 10, y + 38, w - 20, 224, it, 0)
    py = y + 272
    DS.put(b, app_icon('workshop', 48), x + 12, py + 4)
    TK.label(b, x + 72, py + 16, 'Мастерская Мальвины 1.1', TXT, B)
    FR.text(b, R, 12, x + 72, py + 36, 'Скачано 246 из 410 КБ · Workshop.dat', TXT)
    OD.progress(b, x + 72, py + 46, w - 92, 0.6)
    FR.text(b, R, 12, x + 72, py + 80, 'Окном можно пользоваться дальше. Прервётся связь — докачается.', DIM)
    TK.button(b, x + w - 10 - 120, py + 92, 120, 'Отмена', 'normal', False)
    OD.status(b, x, y + h - 24, w, 'Ставится 1 программа · в очереди 0')
    finish(b)
    return b


def cell_d():
    b, (x, y, w, h) = base(2)
    it = [ITEMS[0][:5] + ('have',), ITEMS[1][:5] + ('have',), ITEMS[2], ITEMS[4], ITEMS[5]]
    X, Y, WD, HH = x + 10, y + 8, w - 20, 254
    rows(b, X, Y, WD, HH, it, 1)
    for k, s in enumerate(('на SD2', 'на SD2, поверх встроенной 1.3', 'встроенная', 'встроенная', 'встроенная')):
        yy = Y + 1 + k * 44
        TK.rect(b, X + WD - 150, yy + 4, 130, 18, SEL_D if k == 1 else WHITE)
        rtext(b, R, 12, X + WD - 26, yy + 18, s, TXT if k < 2 else DIM)
    py = y + 272
    DS.put(b, app_icon('paint', 48), x + 12, py + 4)
    TK.label(b, x + 72, py + 16, 'Рисовалка 1.4', TXT, B)
    FR.text(b, R, 12, x + 72, py + 34, 'Обновление лежит на SD2. Если его убрать, заработает версия 1.3 из образа.', TXT)
    TK.button(b, x + w - 10 - 150, py + 92, 150, 'Убрать обновление', 'normal', False)
    TK.button(b, x + w - 10 - 280, py + 92, 120, 'Запустить', 'normal', False)
    OD.status(b, x, y + h - 24, w, 'На SD2 программ: 2 (474 КБ) · встроенные удалить нельзя')
    finish(b)
    return b


def cell_e():
    b = OD.desk('Файлы', ('Файл', 'Правка', 'Вид', 'Перейти', 'Справка'), sd2=True)
    OD.topbar(b, 'Файлы', ('Файл', 'Правка', 'Вид', 'Перейти', 'Справка'))
    OD.dock(b, ['files', 'term', 'settings', 'clock'], ['files'])
    badge(b, lit=True)
    OD.menu(b, 800 - 88 - 30 - 170, 24, [('Обновлений: 2', '', 'disabled'), None, ('Рисовалка 1.4', '', ''), ('Чат IRC 1.1', '', ''), None,
                                  ('Открыть каталог…', '', 'hover')], w=210)
    ax, ay = 90, 230
    for (t, l1, l2, ok), (dx, dy) in zip((
            ('Нет карты SD2', 'Ставить некуда: нет карты SD2.', 'Вставьте карту и нажмите ещё раз.', 'OK'),
            ('Удалить программу', 'Удалить «Мастерскую Мальвины»?', 'Ваши уровни в «Документах» останутся.', 'Удалить'),
            ('Каталог программ', 'Каталог не открылся: нет связи.', 'Показан тот, что загружен вчера.', 'OK'),
            ('Каталог программ', 'Файл не прошёл проверку подписи.', 'Он удалён, прежняя версия на месте.', 'OK')),
            ((0, 0), (330, 0), (0, 160), (330, 160))):
        aw, ah = 310, 140
        x, y = ax + dx, ay + dy
        FR.shadow(b, (x, y, aw, ah))
        FR.window(b, DK.STB, x, y, aw, ah, t, True, buttons=('close',))
        TK.rect(b, x + 1, y + 25, aw - 2, ah - 26, PAGE)
        TK.label(b, x + 18, y + 54, l1, TXT, B)
        TK.label(b, x + 18, y + 74, l2)
        TK.button(b, x + aw - 14 - 90, y + ah - 40, 90, ok, 'normal', True, default=True)
        if ok == 'Удалить':
            TK.button(b, x + aw - 14 - 190, y + ah - 40, 90, 'Отмена', 'normal', True)
    return b


def cell_f():
    b = OD.desk('Программы', ())
    OD.topbar(b, 'Программы', ('Файл', 'Вид'))
    OD.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ch = OD.win(b, 120, 80, 560, 300, 'Значок', True, ('close',))
    for k, (v, n) in enumerate((('A', 'A: коробка и стрелка'), ('B', 'B: сумка с цветком'), ('C', 'C: полка программ'))):
        x = cx + 30 + k * 180
        DS.put(b, store_icon(v, 48), x + 10, cy + 30)
        DS.put(b, store_icon(v, 24), x + 76, cy + 42)
        DS.put(b, store_icon(v, 16), x + 112, cy + 46)
        FR.text(b, R, 12, x, cy + 104, n, TXT)
    for k, kd in enumerate(('term', 'clock')):
        DS.put(b, OD.prog_icon(kd, 48), cx + 40 + k * 100, cy + 160)
    for k, v in enumerate('ABC'):
        DS.put(b, store_icon(v, 48), cx + 240 + k * 100, cy + 160)
    return b


def main():
    OD.sheet('О24: «Каталог программ» (800×600, 1:1; программы, версии и размеры — для примера)',
             [('A: Каталог — всё, что можно поставить; снизу о выбранной', cell_a()),
              ('B: Обновления — старая → новая, что изменилось, «Обновить всё»', cell_b()),
              ('C: идёт установка', cell_c()),
              ('D: Установлено — что на SD2, что встроено; откат обновления', cell_d()),
              ('E: значок обновлений в верхней строке и его меню; сообщения', cell_e()),
              ('F: значок программы, три варианта', cell_f())],
             ['Ставится в /sd2/malvina. Обновлённая встроенная программа запускается с SD2, если её версия новее; без карты — встроенная.',
              'Стрелка в верхней строке видна, только когда есть обновления. Само ничего не ставится.',
              'Каталог и файлы — karabas.uk; подпись каталога и суммы файлов проверяются на Malvina.',
              'Новая версия самой системы: строка вверху «Обновлений» со ссылкой, замена образа пока вручную.'],
             'o24-store.png')


if __name__ == '__main__':
    main()
