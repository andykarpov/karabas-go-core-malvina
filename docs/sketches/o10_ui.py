#!/usr/bin/env python3
"""О10.3 sketch for approval: windows from BASIC (the programs in docs/sketches/o10-basic/: counter.bas, spiral.bas,
money.bas) as they will look - ui's own elements in the approved look (o4_toolkit B, o6_desk), nothing new drawn
by BASIC itself; the new things are the program's name in the top bar, the menus from MENU and the error box.
    python3 docs/sketches/o10_ui.py  ->  docs/sketches/o10-ui.png
"""
import math
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_desk as DK     # noqa: E402
import o7_media as M     # noqa: E402

R, B = FR.REG, FR.BOLD
TXT, OFF, ACC, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.PAGE, TK.LINE
WHITE = (255, 255, 255)
DIM = (100, 106, 116)


def screen(prog, menus=(), open_menu=None):
    b = OD.desk(prog, menus)
    mx = OD.topbar(b, prog, menus, open_menu=open_menu)
    OD.dock(b, ['files', 'term', 'settings'], [])
    return b, mx


def canvas(b, x, y, w, h, draw):
    """MV_UI_OWN: the program's own place, drawn by CLS / LINE / BOX / CIRCLE / TEXT (here by PIL, 4x then down)"""
    S = 4
    im = Image.new('RGB', (w * S, h * S), WHITE)
    draw(ImageDraw.Draw(im), S)
    b[y:y + h, x:x + w] = np.asarray(im.resize((w, h), Image.LANCZOS)).astype(np.int32)


def alert(b, wx, wy, ww, wh, title, lines, buttons, aw=320, mark='!', mcol=(230, 160, 40)):
    """ui's alert (mv_ui_alert) in the middle of its window: the mark, the text, the buttons from the right, the first
    the default"""
    ah = 106 + 18 * len(lines)
    ax, ay = wx + (ww - aw) // 2, wy + (wh - ah) // 2
    FR.shadow(b, (ax, ay, aw, ah))
    keep = b[ay:ay + ah, ax + aw:].copy()   # FR.window's sample lines run past a narrow window: put back
    FR.window(b, DK.STB, ax, ay, aw, ah, title, True, buttons=('close',))
    b[ay:ay + ah, ax + aw:] = keep
    TK.rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
    cx, cy = ax + 1, ay + 25
    FR.put(b, TK.mark('disc', mcol, 16).resize((28, 28), Image.LANCZOS), cx + 15, cy + 15)
    TK.label(b, cx + 29 - FR.width(B, 13, mark) // 2, cy + 34, mark, WHITE, B)
    for k, t in enumerate(lines):
        TK.label(b, cx + 55, cy + 27 + 18 * k, t)
    bw = 110 if max(len(t) for t in buttons) > 8 else 90
    for k, t in enumerate(reversed(buttons)):
        TK.button(b, ax + aw - 14 - bw - k * (bw + 10), ay + ah - 40, bw, t, 'normal', True,
                  default=k == len(buttons) - 1)


# ------------------------------------------------------------------ counter.bas
def counter(b, x=230, y=120, focus=True):
    cx, cy, cw, ch = OD.win(b, x, y, 322, 262, 'Счётчик', focus)
    TK.label(b, cx + 16, cy + 31, 'Нажато: 3')
    TK.field(b, cx + 16, cy + 44, 200, 'Аня', 'normal')
    TK.check(b, cx + 224, cy + 48, 'громко', False)
    rows = ['кто-то нажал(а) 1', 'Аня нажал(а) 2', 'Аня нажал(а) 3']
    TK.rect(b, cx + 16, cy + 76, 288, 92, WHITE)
    TK.frame(b, cx + 16, cy + 76, 288, 92, LINE, cut=False)
    for k, t in enumerate(rows):
        yy = cy + 77 + 20 * k
        if k == 1:
            TK.rect(b, cx + 17, yy, 286, 20, ACC if focus else (210, 216, 226))
        TK.label(b, cx + 24, yy + 15, t, WHITE if k == 1 and focus else TXT)

    def bars(d, S):
        d.rectangle((0, 0, 120 * S, 44 * S), fill=(240, 242, 246))
        for i in range(3):
            d.rectangle(((4 + i * 11) * S, (40 - i * 3) * S, (12 + i * 11) * S, 44 * S), fill=(70, 110, 200))
    canvas(b, cx + 16, cy + 176, 120, 44, bars)
    TK.button(b, cx + 144, cy + 190, 76, 'Нажми', 'normal', True, default=True)
    TK.button(b, cx + 228, cy + 190, 76, 'Выход', 'normal', True)
    return cx, cy, cw, ch


def cell_a():
    b, _ = screen('Счётчик')
    counter(b)
    return b


def cell_b():
    b, _ = screen('Счётчик')
    cx, cy, cw, ch = counter(b, focus=False)
    alert(b, cx, cy, cw, ch, 'Строка', ['Аня нажал(а) 2'], ['OK'], aw=280, mark='i', mcol=(60, 110, 190))
    return b


# ------------------------------------------------------------------ spiral.bas
def cell_c():
    b, _ = screen('Узоры')
    cx, cy, cw, ch = OD.win(b, 130, 70, 522, 386, 'Узоры')

    def rose(d, S):
        for i in range(0, 337, 24):
            d.line((i * S, 0, i * S, 336 * S), fill=(232, 236, 242), width=S)
            d.line((0, i * S, 336 * S, i * S), fill=(232, 236, 242), width=S)
        for a in range(0, 231, 3):
            t = a * math.pi / 180
            r = 140 * abs(math.sin(6 * t / 2))
            x, y = 168 + r * math.cos(t), 168 + r * math.sin(t)
            h = a / 360
            col = tuple(int(255 * v) for v in __import__('colorsys').hsv_to_rgb(h, 0.7, 0.9))
            d.ellipse(((x - 6) * S, (y - 6) * S, (x + 6) * S, (y + 6) * S), outline=col, width=S + 1)
    canvas(b, cx + 12, cy + 12, 336, 336, rose)
    TK.frame(b, cx + 12, cy + 12, 336, 336, LINE, cut=False)
    TK.label(b, cx + 362, cy + 29, 'Лепестков')
    M.slider(b, cx + 362, cy + 38, 146, 0.4)
    TK.label(b, cx + 362, cy + 85, 'Шаг, градусы')
    OD.spin(b, cx + 362, cy + 92, 80, '3')
    TK.label(b, cx + 362, cy + 141, 'Цвет')
    OD.drop(b, cx + 362, cy + 148, 146, 'Радуга')
    TK.check(b, cx + 362, cy + 186, 'сетка', True)
    OD.progress(b, cx + 362, cy + 290, 146, 230 / 360)
    TK.button(b, cx + 362, cy + 316, 70, 'Стоп', 'normal', True, default=True)
    TK.button(b, cx + 438, cy + 316, 70, 'Чисто', 'normal', True)
    return b


# ------------------------------------------------------------------ money.bas
ROWS = [('16.12.2026', 'хлеб, молоко', 'Еда', '214'), ('16.12.2026', 'проездной', 'Дорога', '1 900'),
        ('17.12.2026', 'лампочки', 'Дом', '360'), ('17.12.2026', 'обед', 'Еда', '450'),
        ('18.12.2026', 'такси', 'Дорога', '620')]


def money(b, x=110, y=60, focus=True, tab=0):
    cx, cy, cw, ch = OD.win(b, x, y, 562, 406, 'Расходы', focus)
    TK.tabs(b, cx + 12, cy + 10, ['Список', 'Итоги'], tab, True, w=536)
    TK.frame(b, cx + 12, cy + 36, 536, 334, LINE, cut=False)
    if tab == 1:
        return cx, cy, cw, ch
    TK.field(b, cx + 24, cy + 48, 200, 'что купили', 'normal', placeholder=True)
    OD.drop(b, cx + 232, cy + 48, 120, 'Еда')
    OD.spin(b, cx + 360, cy + 48, 90, '0')
    TK.button(b, cx + 458, cy + 47, 78, 'Добавить', 'normal', True, default=True)
    tx, ty, tw, th = cx + 24, cy + 84, 512, 236
    TK.rect(b, tx, ty, tw, th, WHITE)
    cols = [('Дата', 90), ('Что', tw - 90 - 110 - 90), ('Категория', 110), ('Сумма', 90)]
    DK.gradv(b, tx, ty, tw, 22, (250, 251, 252), (228, 231, 236))
    TK.rect(b, tx, ty + 22, tw, 1, LINE)
    xx = tx
    for k, (n, w) in enumerate(cols):
        if k:
            TK.rect(b, xx, ty + 3, 1, 16, (200, 204, 210))
        if k == 3:
            TK.label(b, xx + w - 8 - FR.width(R, 13, n), ty + 16, n, (60, 66, 74))
        else:
            TK.label(b, xx + 8, ty + 16, n, (60, 66, 74))
        xx += w
    for r, row in enumerate(ROWS):
        yy = ty + 23 + 20 * r
        sel = r == len(ROWS) - 1
        if sel:
            TK.rect(b, tx + 1, yy, tw - 2, 20, ACC if focus else (212, 218, 228))
        xx = tx
        for k, (n, w) in enumerate(cols):
            c = WHITE if sel and focus else (TXT if k == 1 else (90, 96, 106))
            if k == 3:
                TK.label(b, xx + w - 8 - FR.width(R, 13, row[k]), yy + 15, row[k], c)
            else:
                TK.label(b, xx + 8, yy + 15, row[k], c)
            xx += w
    TK.frame(b, tx, ty, tw, th, LINE, cut=False)
    TK.label(b, cx + 24, cy + 347, 'Итого: 3 544', TXT, B)
    return cx, cy, cw, ch


def cell_d():
    menus = ('Файл', 'Справка')
    b, mx = screen('Расходы', menus, open_menu='Файл')
    money(b, focus=True)
    OD.menu(b, mx, 24, [('Открыть…', 'Ctrl+O', 'normal'), ('Сохранить как…', 'Ctrl+S', 'hover'), None,
                        ('Выход', 'Ctrl+Q', 'normal')], w=220)
    return b


def cell_e():
    b, _ = screen('Расходы', ('Файл', 'Справка'))
    cx, cy, cw, ch = money(b, focus=False)
    alert(b, cx, cy, cw, ch, 'Расходы', ['Сохранить изменения?'], ['Сохранить', 'Не сохранять', 'Отмена'], aw=390,
          mark='?')
    return b


# ------------------------------------------------------------------ an error
def cell_f():
    b, _ = screen('Расходы', ('Файл', 'Справка'))
    cx, cy, cw, ch = money(b, focus=False, tab=1)

    def pie(d, S):
        d.rectangle((0, 0, 512 * S, 300 * S), fill=PAGE)
    canvas(b, cx + 24, cy + 48, 512, 300, pie)
    alert(b, cx, cy, cw, ch, 'Ошибка в программе',
          ['money.bas, строка 74:', 'деление на ноль', '', 'Программа остановлена.'],
          ['Закрыть'], aw=330, mark='!', mcol=(200, 60, 50))
    return b


def main():
    OD.sheet('О10.3: окна из Бейсика — примеры counter.bas, spiral.bas, money.bas (800×600, 1:1)',
             [('A: counter.bas — LABEL, FIELD с подсказкой, CHECK, LIST, CANVAS (своё место), BUTTON', cell_a()),
              ('B: counter.bas — Enter на строке списка: MSGBOX "Строка", hist.rows(e.value)', cell_b()),
              ('C: spiral.bas — рисование в CANVAS по таймеру (WAIT EVENT e, 40), SLIDER, NUMBER, DROP, PROGRESS', cell_c()),
              ('D: money.bas — меню окна из MENU, TABS, TABLE с колонками (COLUMN), FIELD / DROP / NUMBER', cell_d()),
              ('E: money.bas — закрыть с изменениями: ASK(…, "Сохранить", "Не сохранять", "Отмена") → 1 / 2 / 3', cell_e()),
              ('F: ошибка во время работы оконной программы — окно ошибки (предлагаю), программа остановлена', cell_f())],
             ['Вид всех элементов — уже утверждённый ui (o4-toolkit B, o6, o7): Бейсик ничего своего не рисует, кроме CANVAS программы.',
              'Тексты примеров — docs/sketches/o10-basic/*.bas: слова Бейсика (WINDOW, элементы, свойства через точку, WAIT EVENT, MENU, PAGE, COLUMN, ADDROW, ASK, MSGBOX, OPENFILE$ / SAVEFILE$, CLS / LINE / BOX / CIRCLE / TEXT, RGB / HSV).',
              'Верхняя строка (вопрос 1): имя программы — заголовок её первого окна («Счётчик»), а не «Бейсик»; то же в Dock и Alt+Tab. Нужна поправка OS-API: процесс меняет своё имя.',
              'Ошибка (вопрос 2): если у программы есть окна — окно «Ошибка в программе» (файл, строка, текст), после «Закрыть» программа кончается; текст идёт и в stderr (терминал).',
              'Меню (вопрос 3): без MENU у окна меню нет (в строке только имя); MENU win, "Файл", "Пункт|Ctrl+O", "-", … — событие MENU, e.value — текст пункта.',
              'Окно закрыли (крестик, Ctrl+W) — событие CLOSED, окно ещё открыто: программа решает сама (E); программа кончилась — все её окна закрываются.',
              'Ручка закрытого окна или элемента — ошибка Бейсика «нет такого элемента» (строка программы), не падение.'],
             'o10-ui.png')


if __name__ == '__main__':
    main()
