#!/usr/bin/env python3
"""О4.7 sketch for approval: the toolkit's elements in the approved frame (B) and desktop (B): the top
bar's menu opened, buttons, text fields, check boxes, radio buttons, a list with a scroll bar, tabs, a
dialog. Two finishes: flat (fills and 1-pixel lines) and raised (the blitter's vertical gradient on
buttons, bars and tabs). Every shape is what the blitter and the CPU can draw: fills, GRADV, lines,
corners cut by one pixel, glyphs and small marks (check, arrows, the radio dot) as A4 masks mixed by
GLYPH; text Liberation Sans 13 / Bold 13.

    python3 docs/sketches/o4_toolkit.py  ->  docs/sketches/o4-toolkit.png
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR   # noqa: E402
import o4_desk as DK    # noqa: E402
import o4_cursor as CU  # noqa: E402

W, H = 800, 600
ACC = (60, 90, 140)                 # the accent: the focused title bar's blue
ACC_L = (84, 116, 170)
TXT, TXT_OFF = (30, 34, 40), (150, 154, 160)
PAGE = (247, 247, 247)
LINE = (150, 158, 170)
FIELD = (255, 255, 255)
R, B = FR.REG, FR.BOLD


def rect(b, x, y, w, h, c):
    FR.rect(b, x, y, w, h, c)


def frame(b, x, y, w, h, c, cut=True):
    rect(b, x + 1, y, w - 2, 1, c)
    rect(b, x + 1, y + h - 1, w - 2, 1, c)
    rect(b, x, y + 1, 1, h - 2, c)
    rect(b, x + w - 1, y + 1, 1, h - 2, c)
    if not cut:
        for xx, yy in ((x, y), (x + w - 1, y), (x, y + h - 1), (x + w - 1, y + h - 1)):
            rect(b, xx, yy, 1, 1, c)


def box(b, x, y, w, h, top, bot, raised):
    """a filled box with corners cut: gradient (raised) or flat"""
    if raised:
        DK.gradv(b, x + 1, y + 1, w - 2, h - 2, top, bot)
    else:
        rect(b, x + 1, y + 1, w - 2, h - 2, bot)


def mark(kind, col, n=16):
    """a small mark as an A4 mask (8x supersampled), coloured: RGBA for FR.put"""
    S = 8
    im = Image.new('L', (n * S, n * S), 0)
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    if kind == 'check':
        d.line(P(3.5, 8.5, 6.5, 11.5, 12.5, 4.5), fill=255, width=int(2 * S), joint='curve')
    elif kind == 'dot':
        d.ellipse(P(5, 5, 11, 11), fill=255)
    elif kind == 'ring':
        d.ellipse(P(1.5, 1.5, 14.5, 14.5), outline=255, width=int(1.1 * S))
    elif kind == 'disc':
        d.ellipse(P(1.5, 1.5, 14.5, 14.5), fill=255)
    elif kind == 'down':
        d.polygon(P(4, 6, 12, 6, 8, 11), fill=255)
    elif kind == 'up':
        d.polygon(P(4, 10, 12, 10, 8, 5), fill=255)
    elif kind == 'right':
        d.polygon(P(6, 4, 11, 8, 6, 12), fill=255)
    a = np.asarray(im.resize((n, n), Image.LANCZOS)).astype(np.int32)
    out = np.zeros((n, n, 4), np.uint8)
    out[..., :3] = col
    out[..., 3] = (a * 15 + 127) // 255 * 17
    return Image.fromarray(out, 'RGBA')


def label(b, x, y, s, col=TXT, font=R):
    return FR.text(b, font, 13, x, y, s, col)


def button(b, x, y, w, text, state, raised, default=False):
    h = 26
    if state == 'disabled':
        top, bot, line, tc = (240, 241, 243), (236, 237, 239), (200, 204, 210), TXT_OFF
    elif state == 'pressed':
        top, bot, line, tc = (196, 204, 216), (212, 218, 228), (110, 120, 136), TXT
    elif state == 'hover':
        top, bot, line, tc = (252, 253, 255), (226, 233, 244), ACC_L, TXT
    else:
        top, bot, line, tc = (255, 255, 255), (228, 231, 236), LINE, TXT
    if default and state != 'disabled':
        top, bot, line, tc = (ACC_L, ACC, (36, 56, 92), (255, 255, 255)) if raised else (ACC, ACC, (36, 56, 92), (255, 255, 255))
        if state == 'hover':
            top, bot = (104, 136, 190), (70, 102, 156)
        if state == 'pressed':
            top, bot = (44, 70, 112), (56, 84, 130)
    if not raised and not default:
        bot = {'normal': (236, 238, 242), 'hover': (222, 230, 242), 'pressed': (200, 208, 220)}.get(state, bot)
    box(b, x, y, w, h, top, bot, raised)
    frame(b, x, y, w, h, line)
    tw = FR.width(R if not default else B, 13, text)
    label(b, x + (w - tw) // 2 + (1 if state == 'pressed' else 0), y + 18 + (1 if state == 'pressed' else 0), text, tc, B if default else R)


def field(b, x, y, w, text, state, placeholder=False, sel=None):
    h = 24
    rect(b, x, y, w, h, FIELD if state != 'disabled' else (240, 241, 243))
    frame(b, x, y, w, h, ACC if state == 'focus' else LINE if state != 'disabled' else (200, 204, 210), cut=False)
    if state == 'focus':
        frame(b, x - 1, y - 1, w + 2, h + 2, (150, 176, 220))
    if sel:
        a, c = sel
        x0 = x + 6 + FR.width(R, 13, text[:a])
        x1 = x + 6 + FR.width(R, 13, text[:c])
        rect(b, x0, y + 4, x1 - x0, 16, (170, 196, 236))
    label(b, x + 6, y + 17, text, TXT_OFF if placeholder or state == 'disabled' else TXT)
    if state == 'focus' and not sel:
        cx = x + 6 + FR.width(R, 13, text)
        rect(b, cx + 1, y + 5, 1, 15, TXT)


def check(b, x, y, text, on, state='normal'):
    rect(b, x, y, 16, 16, FIELD if state != 'disabled' else (240, 241, 243))
    frame(b, x, y, 16, 16, LINE if state != 'disabled' else (200, 204, 210), cut=False)
    if on:
        rect(b, x, y, 16, 16, ACC if state != 'disabled' else (176, 184, 196))
        FR.put(b, mark('check', (255, 255, 255)), x, y)
    label(b, x + 24, y + 13, text, TXT if state != 'disabled' else TXT_OFF)


def radio(b, x, y, text, on):
    FR.put(b, mark('disc', FIELD), x, y)
    FR.put(b, mark('ring', ACC if on else LINE), x, y)
    if on:
        FR.put(b, mark('dot', ACC), x, y)
    label(b, x + 24, y + 13, text)


def scrollbar(b, x, y, h, pos, size, raised):
    rect(b, x, y, 14, h, (236, 238, 242))
    rect(b, x, y, 1, h, (210, 214, 220))
    t = y + 2 + pos
    if raised:
        DK.gradv(b, x + 3, t, 9, size, (200, 206, 216), (176, 184, 196))
    else:
        rect(b, x + 3, t, 9, size, (176, 184, 196))


def listbox(b, x, y, w, h, items, selected, raised, focus=True):
    rect(b, x, y, w, h, FIELD)
    frame(b, x, y, w, h, LINE, cut=False)
    for k, it in enumerate(items):
        yy = y + 1 + 20 * k
        if yy + 20 > y + h - 1:
            break
        if k == selected:
            rect(b, x + 1, yy, w - 16, 20, ACC if focus else (210, 216, 226))
        FR.put(b, DK.small(DK.icon('win' if k % 3 else 'disk'), 16), x + 5, yy + 2)
        label(b, x + 26, yy + 15, it, (255, 255, 255) if k == selected and focus else TXT)
    scrollbar(b, x + w - 15, y + 1, h - 2, 18, 40, raised)


def tabs(b, x, y, names, active, raised, w=None):
    xx = x
    for k, n in enumerate(names):
        tw = FR.width(R if k != active else B, 13, n) + 24
        if k == active:
            rect(b, xx, y, tw, 26, PAGE)
            frame(b, xx, y, tw, 27, LINE)
            rect(b, xx + 1, y, tw - 2, 2, ACC)
            label(b, xx + 12, y + 18, n, TXT, B)
        else:
            box(b, xx, y + 3, tw, 23, (240, 242, 245), (224, 228, 234), raised)
            frame(b, xx, y + 3, tw, 23, (190, 196, 206))
            label(b, xx + 12, y + 19, n, (70, 76, 86))
        xx += tw + 2
    rect(b, x, y + 26, (w or 400), 1, LINE)
    rect(b, xx - 2 if xx - 2 < x else xx - 2, y + 26, 0, 0, LINE)


def menu(b, x, y, items, raised):
    w = 230
    h = sum(8 if it is None else 24 for it in items) + 8
    FR.shadow(b, (x, y, w, h))
    rect(b, x, y, w, h, (250, 250, 251))
    frame(b, x, y, w, h, (120, 128, 140), cut=False)
    yy = y + 4
    for it in items:
        if it is None:
            rect(b, x + 8, yy + 4, w - 16, 1, (214, 218, 224))
            yy += 8
            continue
        text, key, state = it
        if state == 'hover':
            if raised:
                DK.gradv(b, x + 3, yy, w - 6, 24, ACC_L, ACC)
            else:
                rect(b, x + 3, yy, w - 6, 24, ACC)
        tc = (255, 255, 255) if state == 'hover' else TXT_OFF if state == 'disabled' else TXT
        if state == 'checked':
            FR.put(b, mark('check', TXT), x + 6, yy + 4)
        label(b, x + 28, yy + 17, text, tc)
        if key == '>':
            FR.put(b, mark('right', tc), x + w - 22, yy + 4)
        elif key:
            kw = FR.width(R, 13, key)
            label(b, x + w - 12 - kw, yy + 17, key, (220, 226, 236) if state == 'hover' else TXT_OFF)
        yy += 24


def topbar(b, open_menu, prog='Настройки'):
    BH = 24
    rect(b, 0, 0, W, BH, (236, 238, 242))
    rect(b, 0, BH - 1, W, 1, (176, 182, 192))
    FR.put(b, DK.small(DK.icon('logo'), 20), 6, 2)
    x = 32 + label(b, 32, 17, prog, (24, 28, 34), B) + 10
    for m in ('Файл', 'Правка', 'Вид', 'Справка'):
        mw = FR.width(R, 13, m) + 16
        if m == open_menu:
            rect(b, x, 0, mw, BH - 1, ACC)
            mx = x
        label(b, x + 8, 17, m, (255, 255, 255) if m == open_menu else (24, 28, 34))
        x += mw
    label(b, W - 88, 17, 'RU', (60, 66, 74), B)
    label(b, W - 56, 17, '12:45', (24, 28, 34))
    return mx if open_menu else 0


MENU = [('Отменить', 'Ctrl+Z', 'normal'), ('Повторить', 'Ctrl+Y', 'disabled'), None,
        ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'hover'), ('Вставить', 'Ctrl+V', 'normal'), None,
        ('Показывать сетку', '', 'checked'), ('Выделить', '>', 'normal')]


def screen(raised, alert=True, open_menu=None):
    b = np.zeros((H, W, 3), np.int32)
    DK.gradv(b, 0, 24, W, H - 24, DK.TOP, DK.BOT)
    if open_menu:
        mx = topbar(b, open_menu)
        menu(b, mx, 23, MENU, raised)
        arrow = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))
        CU.show(b, arrow, mx + 150, 23 + 4 + 24 * 4 + 8 + 10)
        return b
    # the dialog window: tabs, fields, choices, a list, buttons
    wx, wy, ww, wh = 40, 56, 560, 452
    FR.shadow(b, (wx, wy, ww, wh))
    FR.window(b, DK.STB, wx, wy, ww, wh, 'Настройки', not alert, buttons=('close',))
    rect(b, wx + 1, wy + 25, ww - 2, wh - 26, PAGE)
    cx, cy = wx + 14, wy + 36
    tabs(b, cx, cy, ['Общие', 'Экран', 'Клавиатура', 'Звук'], 1, raised, w=ww - 28)
    y = cy + 46
    label(b, cx, y + 17, 'Имя машины:')
    field(b, cx + 120, y, 200, 'Malvina', 'normal')
    y += 34
    label(b, cx, y + 17, 'Поиск:')
    field(b, cx + 120, y, 200, 'Введите имя…', 'normal', placeholder=True)
    y += 34
    label(b, cx, y + 17, 'Заголовок:')
    field(b, cx + 120, y, 200, 'Рабочий стол', 'focus', sel=(8, 12))
    y += 34
    label(b, cx, y + 17, 'Каталог:')
    field(b, cx + 120, y, 200, '/disk/System', 'disabled')
    y += 44
    check(b, cx, y, 'Тени окон', True)
    check(b, cx, y + 26, 'Часы с секундами', False)
    check(b, cx, y + 52, 'Звук щелчка (нет устройства)', False, 'disabled')
    radio(b, cx + 260, y, '800 × 600', True)
    radio(b, cx + 260, y + 26, '640 × 480', False)
    listbox(b, cx + 350, cy + 46, 182, 142, ['Диск', 'Терминал', 'Документы', 'Калькулятор', 'Рисовалка', 'Часы', 'Ещё одна'], 1, raised)
    by = wy + wh - 44
    button(b, cx, by, 110, 'Справка', 'disabled', raised)
    button(b, wx + ww - 14 - 3 * 110 - 20, by, 110, 'Применить', 'hover', raised)
    button(b, wx + ww - 14 - 2 * 110 - 10, by, 110, 'Отмена', 'normal', raised)
    button(b, wx + ww - 14 - 110, by, 110, 'OK', 'normal', raised, default=True)
    if alert:                       # a small alert box over it (the dialog loses the focus)
        ax, ay, aw, ah = 470, 400, 300, 130
        FR.shadow(b, (ax, ay, aw, ah))
        FR.window(b, DK.STB, ax, ay, aw, ah, 'Вопрос', True, buttons=('close',))
        rect(b, ax + 1, ay + 25, aw - 2, ah - 26, PAGE)
        FR.put(b, mark('disc', (230, 160, 40), 16).resize((28, 28), Image.LANCZOS), ax + 16, ay + 40)
        label(b, ax + 28, ay + 59, '!', (255, 255, 255), B)
        label(b, ax + 56, ay + 52, 'Сохранить изменения')
        label(b, ax + 56, ay + 70, 'перед выходом?')
        button(b, ax + aw - 14 - 2 * 90 - 10, ay + ah - 40, 90, 'Нет', 'pressed', raised)
        button(b, ax + aw - 14 - 90, ay + ah - 40, 90, 'Да', 'normal', raised, default=True)
    topbar(b, None)
    return b


def main():
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    shots = [('A', 'плоский: заливки и линии в 1 пиксель', screen(False)),
             ('B', 'объёмный: градиент блиттера на кнопках, вкладках, ползунке и пункте меню', screen(True))]
    menus = [screen(False, open_menu='Правка')[:300, :420], screen(True, open_menu='Правка')[:300, :420]]
    CW = 1640
    zy = 40 + H + 40 + 340
    canvas = Image.new('RGB', (CW, zy + 2 * 130 + 140), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: элементы (toolkit) — меню из верхней строки, кнопки, поля, флажки, переключатели, список, вкладки, диалог', font=bold, fill=(0, 0, 0))
    for k, (n, ru, s) in enumerate(shots):
        x = 10 + k * (W + 20)
        d.text((x, 34), '%s: %s' % (n, ru), font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(s.astype(np.uint8)), (x, 56))
    for k, m in enumerate(menus):
        x = 10 + k * (W + 20)
        d.text((x, 40 + H + 30), '%s: меню «Правка» из верхней строки (1:1)' % ('A' if not k else 'B'), font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(m.astype(np.uint8)), (x, 40 + H + 52))
    # x2: the buttons in their states, both finishes
    for k, raised in enumerate((False, True)):
        b = np.zeros((40, 800, 3), np.int32)
        b[:, :] = PAGE
        x = 8
        for st, dflt in (('normal', False), ('hover', False), ('pressed', False), ('disabled', False), ('normal', True), ('hover', True), ('pressed', True)):
            button(b, x, 7, 104, 'Кнопка' if not dflt else 'OK', st, raised, default=dflt)
            x += 112
        im = Image.fromarray(b.astype(np.uint8)).resize((1600, 80), Image.NEAREST)
        y = zy + 20 + k * 130
        d.text((10, y - 20), '×2, %s: обычная · наведена · нажата · недоступна · по умолчанию (Enter): обычная · наведена · нажата' % ('плоский A' if not raised else 'объёмный B'), font=ui, fill=(40, 40, 40))
        canvas.paste(im, (10, y + 4))
    y = zy + 2 * 130 + 20
    notes = ['Всё рисуется блиттером и процессором: заливки, GRADV, линии, углы срезаны на пиксель (без скруглений), значки и галочки — маски A4 (GLYPH).',
             'Цвет выделения — синий заголовка окна в фокусе. Поле в фокусе — синяя рамка и светлый ореол, курсор ввода — черта (спрайт или линия).',
             'Меню строки сверху открывается окном на своём слое с тенью; пункт под мышью — синий; клавиши справа; «>» — подменю.',
             'Решить: отделку (A / B); всё остальное — замечаниями по элементам.']
    for i, t in enumerate(notes):
        d.text((10, y + i * 22), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o4-toolkit.png'))


if __name__ == '__main__':
    main()
