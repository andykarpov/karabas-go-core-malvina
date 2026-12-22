#!/usr/bin/env python3
"""О41 sketches for discussion: the weather in the top bar (o41-weather.png). The place is made up (Лукоморье).
    A  the bar: an icon of the weather + the temperature, left of the updates / the volume; widest case (−12°, Safe mode)
    B1 a click: now + today + 3 days as columns;  B2 the same, 5 days as columns;  B3 7 days as rows with a range bar
    C  Settings, a page «Погода»: by the address (IP) or a place found by name;  D  the icons (10 groups of WMO codes)
    python3 docs/sketches/o41_weather.py  ->  docs/sketches/o41-weather.png"""
import os
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(H, '..', '..')
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def fnt(s, b=False): return ImageFont.truetype(FB if b else F, s)
r11, r12, r13, b12, b13, b16 = fnt(11), fnt(12), fnt(13), fnt(12, 1), fnt(13, 1), fnt(16, 1)
big = fnt(30)
ACC = (57, 89, 140)
D = dict(menu=(41, 48, 66), line=(74, 93, 123), sep=(74, 82, 100), txt=(255, 255, 255), off=(150, 158, 176), dim=(110, 118, 136),
         bar=(18, 22, 34), bartxt=(226, 230, 238))
BLUE, GREY = (80, 150, 230), (150, 160, 175)

# --- the icons: SVG 48 x 48 (rendered at 16, 24, 48) ---
SUN = '<circle cx="24" cy="24" r="9" fill="#F5B82E" stroke="#D9921A" stroke-width="1.5"/>' + ''.join(
    f'<path d="M24 {24 - 13}V{24 - 17}" stroke="#F5B82E" stroke-width="3" stroke-linecap="round" transform="rotate({a} 24 24)"/>' for a in range(0, 360, 45))
MOON = '<path d="M30 8A16 16 0 1 0 40 32A13 13 0 0 1 30 8Z" fill="#E8E2B0" stroke="#B8AE70" stroke-width="1.5"/>'
def cloud(dx=0, dy=0, s=1.0, fill='#E4E8EE', edge='#8A96A8'):
    return (f'<g transform="translate({dx} {dy}) scale({s})"><path d="M12 38H36A8 8 0 0 0 36 22A11 11 0 0 0 15 20A9 9 0 0 0 12 38Z" '
            f'fill="{fill}" stroke="{edge}" stroke-width="2" stroke-linejoin="round"/></g>')
def drops(n, y=40, c='#3C8CE6', long=False):
    xs = [16, 24, 32][:n] if n < 3 else [14, 22, 30]
    return ''.join(f'<path d="M{x + 2} {y}L{x - 1} {y + (8 if long else 5)}" stroke="{c}" stroke-width="2.5" stroke-linecap="round"/>' for x in xs)
def flakes():
    out = ''
    for x, y in ((15, 42), (24, 44), (33, 42)):
        for a in (0, 60, 120):
            out += f'<path d="M{x} {y - 3.5}V{y + 3.5}" stroke="#7AB4F0" stroke-width="1.8" stroke-linecap="round" transform="rotate({a} {x} {y})"/>'
    return out
ICONS = {
    'ясно': SUN,
    'ясно, ночь': MOON,
    'малооблачно': '<g transform="translate(6 -4) scale(0.8)">' + SUN + '</g>' + cloud(2, 6, 0.85),
    'малооблачно, ночь': '<g transform="translate(6 -4) scale(0.8)">' + MOON + '</g>' + cloud(2, 6, 0.85),
    'пасмурно': cloud(6, -6, 0.75, '#C8CED8', '#7A8698') + cloud(0, 2),
    'туман': cloud(0, -6) + ''.join(f'<path d="M{8 + k * 3} {36 + k * 5}H{40 - k * 3}" stroke="#9AA6B8" stroke-width="2.5" stroke-linecap="round"/>' for k in range(2)),
    'морось': cloud(0, -6) + drops(3, 38),
    'дождь': cloud(0, -6) + drops(3, 36, '#2C78D8', True),
    'снег': cloud(0, -8) + flakes(),
    'гроза': cloud(0, -8) + '<path d="M26 30L18 41H24L20 48L31 36H25L29 30Z" fill="#F5C030" stroke="#C89010" stroke-width="1"/>',
}
def icon(name, size):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 48 48">{ICONS[name]}</svg>'
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'i.svg'); open(p, 'w').write(svg)
        o = os.path.join(d, 'i.png')
        subprocess.run(['rsvg-convert', '-w', str(size), '-h', str(size), p, '-o', o], check=True)
        return Image.open(o).convert('RGBA')

DAYS = [('Ср', '23', 'снег', -1, -6, '2 мм'), ('Чт', '24', 'пасмурно', 0, -4, ''), ('Пт', '25', 'малооблачно', 2, -3, ''),
        ('Сб', '26', 'дождь', 4, 0, '5 мм'), ('Вс', '27', 'ясно', 1, -8, ''), ('Пн', '28', 'гроза', 6, 1, '8 мм'), ('Вт', '29', 'туман', 3, -1, '')]

def bar_cell(temp='−3°', ico='пасмурно', safe=False, lit=False):
    W = 800
    im = Image.new('RGB', (W, 24), D['bar'])
    d = ImageDraw.Draw(im)
    x = W - 62
    d.text((x + 6, 4), '18:01', font=r13, fill=D['bartxt'])
    d.text((W - 88, 5), 'RU', font=b12, fill=(170, 180, 200))
    # the volume
    vx = W - 118
    d.polygon([(vx + 6, 9), (vx + 10, 9), (vx + 15, 4), (vx + 15, 19), (vx + 10, 14), (vx + 6, 14)], fill=D['bartxt'])
    d.arc((vx + 14, 6, vx + 22, 17), -60, 60, fill=D['bartxt'])
    # the updates' arrow
    ux = vx - 28
    d.polygon([(ux + 8, 5), (ux + 8, 13), (ux + 4, 13), (ux + 9, 18), (ux + 14, 13), (ux + 10, 13), (ux + 10, 5)], fill=(110, 190, 120))
    # the weather
    tw = int(d.textlength(temp, font=r13))
    wx = ux - 12 - (20 + tw)
    if lit: d.rectangle((wx - 6, 0, wx + 20 + tw + 6, 22), fill=ACC)
    im.paste(icon(ico, 18), (wx, 3), icon(ico, 18))
    d.text((wx + 21, 4), temp, font=r13, fill=(255, 255, 255) if lit else D['bartxt'])
    sw = 0
    if safe:
        t = 'Безопасный режим'; sw = int(d.textlength(t, font=r13)) + 16
        d.rectangle((wx - 14 - sw, 3, wx - 14, 20), fill=(230, 160, 40)); d.text((wx - 6 - sw, 4), t, font=r13, fill=(255, 255, 255))
    d.text((8, 4), '✿', font=r13, fill=(120, 170, 240)); d.text((40, 4), 'Норка', font=b13, fill=(255, 255, 255))
    x = 100
    lim = (wx - 14 - sw if safe else wx - 6) - 8          # the titles that do not fit are left out (as wm does)
    for m in ('Файл', 'Правка', 'Вид', 'Закладки', 'Справка'):
        mw = int(d.textlength(m, font=r13))
        if x + mw > lim: break
        d.text((x, 4), m, font=r13, fill=D['bartxt']); x += mw + 16
    d.line((0, 23, W, 23), fill=(40, 46, 60))
    return im, wx

def head(d, im, w):
    d.text((14, 10), 'Лукоморье', font=b13, fill=D['txt'])
    t = 'по IP · 21:00'
    d.text((w - 14 - d.textlength(t, font=r11), 12), t, font=r11, fill=D['off'])
    ic = icon('пасмурно', 48); im.paste(ic, (12, 32), ic)
    d.text((68, 34), '−3°', font=big, fill=D['txt'])
    d.text((140, 36), 'Пасмурно', font=r13, fill=D['txt'])
    d.text((140, 54), 'ощущается −8°', font=r12, fill=D['off'])
    d.text((14, 88), 'ветер 4 м/с, СЗ · влажность 86 %', font=r12, fill=D['off'])
    d.text((14, 105), 'давление 752 мм · восход 7:55, закат 15:57', font=r12, fill=D['off'])
    d.line((10, 126, w - 10, 126), fill=D['sep'])

def pop_cols(n):
    w = 300 if n == 3 else 330
    h = 244
    im = Image.new('RGB', (w, h), D['menu']); d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=D['line'])
    head(d, im, w)
    cw = (w - 20) // n
    for k in range(n):
        wd, dd, ic, hi, lo, pr = DAYS[k]
        cx = 10 + k * cw + cw // 2
        lab = 'Сегодня' if k == 0 else f'{wd} {dd}'
        d.text((cx - d.textlength(lab, font=r12) / 2, 134), lab, font=b12 if k == 0 else r12, fill=D['txt'] if k == 0 else D['off'])
        s = 32 if n == 3 else 24
        i2 = icon(ic, s); im.paste(i2, (cx - s // 2, 154), i2)
        t = f'{hi:+d}°'.replace('-', '−').replace('+0', '0')
        d.text((cx - d.textlength(t, font=b13) / 2, 192), t, font=b13, fill=D['txt'])
        t = f'{lo:+d}°'.replace('-', '−').replace('+0', '0')
        d.text((cx - d.textlength(t, font=r12) / 2, 210), t, font=r12, fill=D['off'])
        if pr: d.text((cx - d.textlength(pr, font=r11) / 2, 226), pr, font=r11, fill=BLUE)
    return im

def pop_rows():
    w, h = 320, 136 + 7 * 24 + 10
    im = Image.new('RGB', (w, h), D['menu']); d = ImageDraw.Draw(im)
    d.rectangle((0, 0, w - 1, h - 1), outline=D['line'])
    head(d, im, w)
    lo_all, hi_all = min(x[4] for x in DAYS), max(x[3] for x in DAYS)
    for k, (wd, dd, ic, hi, lo, pr) in enumerate(DAYS):
        y = 134 + k * 24
        lab = 'Сегодня' if k == 0 else f'{wd} {dd}'
        d.text((14, y + 4), lab, font=b12 if k == 0 else r12, fill=D['txt'])
        i2 = icon(ic, 20); im.paste(i2, (80, y + 1), i2)
        if pr: d.text((106, y + 5), pr, font=r11, fill=BLUE)
        t1 = f'{lo:+d}°'.replace('-', '−').replace('+0', '0'); t2 = f'{hi:+d}°'.replace('-', '−').replace('+0', '0')
        d.text((178 - d.textlength(t1, font=r12), y + 4), t1, font=r12, fill=D['off'])
        x0, x1 = 186, 266
        d.rounded_rectangle((x0, y + 9, x1, y + 13), 2, fill=(60, 68, 88))
        a = x0 + (lo - lo_all) * (x1 - x0) // (hi_all - lo_all); b = x0 + (hi - lo_all) * (x1 - x0) // (hi_all - lo_all)
        d.rounded_rectangle((a, y + 9, b, y + 13), 2, fill=(120, 170, 230) if hi <= 0 else (230, 180, 90))
        d.text((274, y + 4), t2, font=b12, fill=D['txt'])
    return im

def settings():
    im = Image.open(os.path.join(ROOT, 'sdk/tests/o39bar/ref/s1.png')).convert('RGB')
    d = ImageDraw.Draw(im)
    W0, Y0 = 62, 76
    im2 = im.crop((W0, Y0, W0 + 660, Y0 + 440)).copy(); d = ImageDraw.Draw(im2)
    d.rectangle((0, 0, 659, 23), fill=(56, 88, 140)); d.text((9, 4), 'Настройки — Погода', font=b13, fill=(255, 255, 255))
    page = (33, 40, 57); side = (24, 32, 49)
    d.rectangle((171, 24, 658, 438), fill=page)
    # the side list: a new row
    d.rectangle((4, 148, 165, 168), fill=(46, 68, 106))
    for y, t in ((39, 'Язык и клавиатура'), (63, 'Вид'), (87, 'Дата и время'), (111, 'Автозапуск'), (135, 'О системе')):
        pass
    d.rectangle((4, 26, 166, 437), fill=side)
    rows = ['Язык и клавиатура', 'Вид', 'Дата и время', 'Погода', 'Автозапуск', 'О системе']
    for k, t in enumerate(rows):
        y = 28 + k * 24
        if t == 'Погода': d.rectangle((4, y, 165, y + 21), fill=(46, 68, 106)); ic = icon('малооблачно', 16); im2.paste(ic, (14, y + 3), ic)
        else: d.rectangle((14, y + 4, 27, y + 17), outline=(110, 130, 160))
        d.text((36, y + 3), t, font=r13, fill=(226, 230, 238))
    X = 190
    d.text((X, 44), 'Погода', font=b13, fill=(226, 230, 238))
    box = (150, 170, 190)
    def check(y, on, t):
        d.rectangle((X + 150, y, X + 165, y + 15), fill=(58, 90, 140) if on else (16, 24, 41), outline=box)
        if on: d.line((X + 153, y + 8, X + 157, y + 12, X + 163, y + 4), fill=(255, 255, 255), width=2)
        d.text((X + 174, y), t, font=r13, fill=(226, 230, 238))
    def radio(y, on, t, c=(226, 230, 238)):
        d.ellipse((X + 150, y + 1, X + 164, y + 15), outline=box, fill=(16, 24, 41))
        if on: d.ellipse((X + 154, y + 5, X + 160, y + 11), fill=(120, 170, 240))
        d.text((X + 174, y), t, font=r13, fill=c)
    d.text((X, 80), 'На верхней строке:', font=r13, fill=(226, 230, 238)); check(80, True, 'значок и температура')
    d.text((X, 116), 'Место:', font=r13, fill=(226, 230, 238))
    radio(116, False, 'по адресу в сети (IP) — сейчас: Лукоморье')
    radio(140, True, 'выбранное:')
    d.rectangle((X + 262, 136, X + 400, 159), fill=(16, 24, 41), outline=(80, 96, 122)); d.text((X + 269, 140), 'Тридевят', font=r13, fill=(226, 230, 238))
    d.rectangle((X + 408, 136, X + 458, 159), fill=(56, 74, 104), outline=(80, 96, 122)); d.text((X + 416, 140), 'Найти', font=r13, fill=(255, 255, 255))
    res = ['Тридевятое царство, Сказочная обл.', 'Тридевятка, Лесной край', 'Тридевятово, Озёрный р-н']
    d.rectangle((X + 150, 166, X + 458, 166 + 3 * 22 + 4), fill=(16, 24, 41), outline=(80, 96, 122))
    for k, t in enumerate(res):
        if k == 0: d.rectangle((X + 151, 168, X + 457, 189), fill=(46, 68, 106))
        d.text((X + 158, 170 + k * 22), t, font=r13, fill=(226, 230, 238))
    d.text((X, 256), 'Температура:', font=r13, fill=(226, 230, 238)); radio(256, True, '°C'); 
    d.ellipse((X + 220, 257, X + 234, 271), outline=box, fill=(16, 24, 41)); d.text((X + 244, 256), '°F', font=r13, fill=(226, 230, 238))
    t = ['Прогноз — с karabas.uk (данные Open-Meteo, CC BY 4.0), раз в 30 минут,',
         'когда есть сеть. Место по IP определяет сервер; выбранное хранится',
         'в /disk/System/Settings/weather.cfg.']
    for k, s in enumerate(t): d.text((X, 300 + k * 18), s, font=r12, fill=(120, 132, 150))
    return im2

def main():
    W = 1400
    out = Image.new('RGB', (W, 1250), (255, 255, 255)); d = ImageDraw.Draw(out)
    d.text((20, 12), 'О41 — погода на верхней строке (эскиз для обсуждения; место выдумано)', font=fnt(18, 1), fill=(20, 20, 20))
    y = 48
    d.text((20, y), 'A. Верхняя строка: значок + температура, слева от стрелки обновлений и громкости; ниже — щелчок (подсвечен), и самый широкий случай', font=r13, fill=(60, 60, 60))
    b1, _ = bar_cell(); b2, _ = bar_cell(lit=True); b3, _ = bar_cell('−12°', 'снег', safe=True)
    for k, b in enumerate((b1, b2, b3)): out.paste(b, (20, y + 22 + k * 30))
    y += 130
    d.text((20, y), 'B1. Щелчок: сейчас + сегодня + 3 дня', font=b13, fill=(20, 20, 20))
    d.text((360, y), 'B2. То же, 5 дней', font=b13, fill=(20, 20, 20))
    d.text((730, y), 'B3. 7 дней строками, полоска — разброс температур за неделю', font=b13, fill=(20, 20, 20))
    out.paste(pop_cols(3), (20, y + 24)); out.paste(pop_cols(5), (360, y + 24)); out.paste(pop_rows(), (730, y + 24))
    y += 24 + 322
    d.text((20, y), 'C. «Настройки» → «Погода»: место по IP или найденное по имени (поиск — на сервере)', font=b13, fill=(20, 20, 20))
    out.paste(settings(), (20, y + 24))
    X = 720
    d.text((X, y), 'D. Значки (10 групп кодов погоды WMO): 48, 24, 16 px', font=b13, fill=(20, 20, 20))
    for k, n in enumerate(ICONS):
        yy = y + 30 + k * 52
        for bg, x0 in (((41, 48, 66), X), ((250, 250, 251), X + 150)):
            out.paste(Image.new('RGB', (124, 50), bg), (x0, yy))
            for s, xx in ((48, 2), (24, 64), (16, 96)):
                ic = icon(n, s); out.paste(ic, (x0 + xx, yy + 1 + (48 - s) // 2), ic)
        d.text((X + 266, yy + 16), n, font=r13, fill=(40, 40, 40))
    out.crop((0, 0, W, y + 30 + 10 * 52 + 10)).save(os.path.join(H, 'o41-weather.png'))

main()
