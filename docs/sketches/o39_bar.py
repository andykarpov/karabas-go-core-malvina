#!/usr/bin/env python3
"""О39 sketches for approval: the top bar's keymap and clock (o39-bar.png). Drawn over the system's own frame
(tests/o28power/ref/menu.png, the dark theme; the light one for the calendar too), 1:1:
    A  a click on the keymap: the next one (as Ctrl+Shift); B  the right button: the keymaps, the current ticked
    C  a click on the clock: the time, the date, the month (variant В: ◀ ▶ through the months, «Сегодня»)
    D  the same, another month shown; E  the light theme; F  the right button on the clock: a menu
    python3 docs/sketches/o39_bar.py  ->  docs/sketches/o39-bar.png
"""
import calendar
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
r13, b12, b13, r12, r11 = (ImageFont.truetype(F, 13), ImageFont.truetype(FB, 12), ImageFont.truetype(FB, 13),
                           ImageFont.truetype(F, 12), ImageFont.truetype(F, 11))
big = ImageFont.truetype(F, 30)
ACC = (57, 89, 140)
DARK = dict(menu=(41, 48, 66), line=(74, 93, 123), sep=(74, 82, 100), txt=(255, 255, 255), off=(150, 158, 176),
            pop=(33, 40, 57), frame=(74, 93, 123), dim=(110, 118, 136), wkend=(214, 140, 140), hover=(49, 65, 90))
LIGHT = dict(menu=(250, 250, 251), line=(123, 130, 140), sep=(214, 218, 224), txt=(24, 28, 34), off=(130, 136, 146),
             pop=(255, 251, 255), frame=(123, 130, 140), dim=(170, 176, 186), wkend=(190, 60, 60), hover=(220, 230, 244))
CW, CH = 430, 320                      # a cell: the right top of the screen


def screen(light=False):
    im = Image.open(os.path.join(ROOT, 'sdk/tests/o28power/ref/menu.png')).convert('RGB')
    px = im.load()
    for y in range(24, 300):            # the logo's menu and the windows away: the desktop's gradient of x 600
        c = px[600, y]
        for x in range(0, 430):
            px[x, y] = c
    if light:                           # the light bar (tests/o7vol)
        d = ImageDraw.Draw(im)
        d.rectangle((0, 0, 799, 22), fill=(236, 238, 242))
        d.line((0, 23, 799, 23), fill=(176, 182, 192))
    return im


def bar(im, km='EN', km_lit=False, clock_lit=False, light=False):
    d = ImageDraw.Draw(im)
    bg = (236, 238, 242) if light else (16, 24, 41)
    d.rectangle((700, 0, 799, 22), fill=bg)
    fg = (24, 28, 34) if light else (255, 255, 255)
    if km_lit:
        d.rectangle((704, 0, 736, 22), fill=ACC)
    if clock_lit:
        d.rectangle((738, 0, 799, 22), fill=ACC)
    d.text((712, 5), km, font=b12, fill=(255, 255, 255) if km_lit or not light else (60, 66, 74))
    d.text((744, 4), '18:01', font=r13, fill=(255, 255, 255) if clock_lit else fg)


def shadow(im, box):
    sh = Image.new('L', im.size, 0)
    ImageDraw.Draw(sh).rectangle((box[0] + 3, box[1] + 3, box[2] + 3, box[3] + 3), fill=90)
    from PIL import ImageFilter
    sh = sh.filter(ImageFilter.GaussianBlur(3))
    im.paste((0, 0, 0), (0, 0), sh)


def menu(im, x, y, items, w, T):
    h = sum(8 if it is None else 24 for it in items) + 8
    shadow(im, (x, y, x + w, y + h))
    d = ImageDraw.Draw(im)
    d.rectangle((x, y, x + w - 1, y + h - 1), fill=T['menu'], outline=T['line'])
    yy = y + 4
    for it in items:
        if it is None:
            d.line((x + 8, yy + 4, x + w - 9, yy + 4), fill=T['sep'])
            yy += 8
            continue
        text, key, state = it
        if state == 'hover':
            d.rectangle((x + 3, yy, x + w - 4, yy + 23), fill=(49, 65, 90) if T is DARK else ACC)
        c = T['off'] if state == 'off' else (255, 255, 255) if state == 'hover' else T['txt']
        if state == 'tick' or (state == 'hover' and key == 'tick'):
            d.line((x + 9, yy + 12, x + 13, yy + 16), fill=c, width=2)
            d.line((x + 13, yy + 16, x + 20, yy + 7), fill=c, width=2)
        d.text((x + 28, yy + 4), text, font=r13, fill=c)
        if key and key != 'tick':
            kw = d.textlength(key, font=r13)
            d.text((x + w - 12 - kw, yy + 4), key, font=r13, fill=T['off'])
        yy += 24
    return h


MONTHS = ['Январь', 'Февраль', 'Март', 'Апрель', 'Май', 'Июнь', 'Июль', 'Август', 'Сентябрь', 'Октябрь', 'Ноябрь', 'Декабрь']


def arrow(d, cx, cy, left, c):
    s = -1 if left else 1
    d.polygon([(cx - 3 * s, cy - 5), (cx + 3 * s, cy), (cx - 3 * s, cy + 5)], fill=c)


def popover(im, y0, m, T, hover=None):
    w, h = 236, 292
    x = 800 - w - 4
    shadow(im, (x, y0, x + w, y0 + h))
    d = ImageDraw.Draw(im)
    d.rectangle((x, y0, x + w - 1, y0 + h - 1), fill=T['pop'], outline=T['frame'])
    tw = d.textlength('18:01:15', font=big)
    d.text((x + (w - tw) / 2, y0 + 10), '18:01:15', font=big, fill=T['txt'])
    s = 'вторник, 22 декабря 2026'
    d.text((x + (w - d.textlength(s, font=r13)) / 2, y0 + 50), s, font=r13, fill=T['off'])
    d.line((x + 10, y0 + 74, x + w - 11, y0 + 74), fill=T['sep'])
    y, mo = m
    head = MONTHS[mo - 1] + ' ' + str(y)
    d.text((x + (w - d.textlength(head, font=b13)) / 2, y0 + 82), head, font=b13, fill=T['txt'])
    for left, ax in ((True, x + 18), (False, x + w - 18)):
        if hover == ('<' if left else '>'):
            d.rectangle((ax - 10, y0 + 80, ax + 10, y0 + 100), fill=T['hover'])
        arrow(d, ax, y0 + 90, left, T['txt'])
    cw, gx = 30, x + (w - 7 * 30) // 2
    for k, n in enumerate(['Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб', 'Вс']):
        d.text((gx + k * cw + (cw - d.textlength(n, font=r11)) / 2, y0 + 108), n, font=r11, fill=T['wkend'] if k >= 5 else T['off'])
    cal = calendar.Calendar(0).monthdatescalendar(y, mo)
    while len(cal) < 6:
        last = cal[-1][-1]
        import datetime
        cal.append([last + datetime.timedelta(days=i + 1) for i in range(7)])
    for r, week in enumerate(cal):
        for k, day in enumerate(week):
            cx, cy = gx + k * cw, y0 + 128 + r * 22
            t = str(day.day)
            inm = day.month == mo
            c = (T['wkend'] if k >= 5 else T['txt']) if inm else T['dim']
            if (day.year, day.month, day.day) == (2026, 12, 22):
                d.rounded_rectangle((cx + 2, cy - 1, cx + cw - 3, cy + 19), 4, fill=ACC)
                c = (255, 255, 255)
            d.text((cx + (cw - d.textlength(t, font=r12)) / 2, cy + 2), t, font=r12, fill=c)
    today = m == (2026, 12)
    bw = 92
    bx, by = x + (w - bw) // 2, y0 + h - 32
    d.rounded_rectangle((bx, by, bx + bw, by + 23), 3, fill=T['pop'], outline=T['dim'] if today else T['frame'])
    s = 'Сегодня'
    d.text((bx + (bw - d.textlength(s, font=r13)) / 2, by + 4), s, font=r13, fill=T['dim'] if today else T['txt'])


def cut(im):
    return im.crop((800 - CW, 0, 800, CH))


def cells():
    out = []
    a0 = screen(); bar(a0, 'EN')
    a1 = screen(); bar(a1, 'RU')
    a = Image.new('RGB', (CW, CH), (255, 255, 255))
    a.paste(cut(a0).crop((0, 0, CW, 60)), (0, 20))
    a.paste(cut(a1).crop((0, 0, CW, 60)), (0, 120))
    da = ImageDraw.Draw(a)
    da.text((10, 2), 'до щелчка', font=r12, fill=(80, 80, 80))
    da.text((10, 102), 'после: следующая из включённых (как Ctrl+Shift)', font=r12, fill=(80, 80, 80))
    out.append(('A. Щелчок по раскладке: следующая', a))
    b = screen(); bar(b, 'EN', km_lit=True)
    menu(b, 800 - 250 - 50, 24, [('EN  английская (US)', 'tick', 'tick'), ('RU  русская (ЙЦУКЕН)', '', 'hover'),
                                 ('UA  українська (ЙЦУКЕН)', '', 'normal'), None,
                                 ('Переключать: Ctrl+Shift', '', 'off'), ('Настройки клавиатуры…', '', 'normal')], 250, DARK)
    out.append(('B. Правая кнопка на раскладке: список, выбор — смена', cut(b)))
    c = screen(); bar(c, clock_lit=True); popover(c, 24, (2026, 12), DARK)
    out.append(('C. Щелчок по часам: время, дата, месяц (вариант В)', cut(c)))
    dd = screen(); bar(dd, clock_lit=True); popover(dd, 24, (2027, 1), DARK, hover='>')
    out.append(('D. ▶ — следующий месяц; «Сегодня» — назад к текущему', cut(dd)))
    e = screen(light=True); bar(e, clock_lit=True, light=True); popover(e, 24, (2026, 12), LIGHT)
    out.append(('E. То же в светлой теме', cut(e)))
    f = screen(); bar(f, clock_lit=True)
    menu(f, 800 - 250 - 4, 24, [('Календарь', '', 'normal'), None, ('Настройки даты и времени…', '', 'hover')], 250, DARK)
    out.append(('F. Правая кнопка на часах: меню', cut(f)))
    return out


def main():
    cs = cells()
    ui = ImageFont.truetype(F, 14)
    bold = ImageFont.truetype(FB, 17)
    notes = ['Окно часов закрывается щелчком мимо, Esc или новым щелчком по часам; время в нём идёт (секунды).',
             'Колёсико над календарём — месяцы; «Сегодня» серая, пока показан текущий месяц.',
             'Меню раскладок: только включённые в «Настройках»; пункт «Переключать: …» — подсказка (серый, не выбирается).',
             '«Настройки клавиатуры…» / «Настройки даты и времени…» открывают «Настройки» на своей странице.']
    canvas = Image.new('RGB', (2 * CW + 30, 40 + 3 * (CH + 34) + 24 * len(notes) + 20), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О39 · верхняя строка: раскладка и часы по щелчку', font=bold, fill=(0, 0, 0))
    for k, (cap, s) in enumerate(cs):
        x, y = 10 + (k % 2) * (CW + 10), 40 + (k // 2) * (CH + 34)
        d.text((x, y), cap, font=ui, fill=(0, 0, 0))
        canvas.paste(s, (x, y + 22))
    y = 40 + 3 * (CH + 34)
    for i, t in enumerate(notes):
        d.text((10, y + 4 + i * 24), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o39-bar.png'))


if __name__ == '__main__':
    main()
