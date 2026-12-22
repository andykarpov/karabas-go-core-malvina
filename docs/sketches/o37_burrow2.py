#!/usr/bin/env python3
"""O37, the user's remarks 2026-12-22: loading seen, the hand over links, keyboard over links, the reload icon.
The base: a real frame of the test (o37-base-menu.png = o37burrow b2). Writes o37-burrow2.png."""
import math, os, re
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(H, '../..')
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
FM = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'
WIN = (30, 24, 771, 560)
LINK = (58, 95, 160)
SEL = (214, 228, 248)
SELB = (120, 160, 215)


def cursors():
    t = open(os.path.join(ROOT, 'sdk/os/wm/cursors.h')).read()
    hot = [tuple(map(int, m)) for m in re.findall(r'\{ (\d+), (\d+) \}', t.split('cursor_hot')[1].split(';')[0])]
    out = []
    for blk in t.split('cursor_img')[1].split('{ /*')[1:]:
        v = [int(x, 16) for x in re.findall(r'0x([0-9A-F]{4})', blk)][:1024]
        im = Image.new('RGBA', (32, 32))
        im.putdata([(((c >> 8) & 15) * 17, ((c >> 4) & 15) * 17, (c & 15) * 17, (c >> 12) * 17) for c in v])
        out.append(im)
    return out, hot


CUR, HOT = cursors()


def put_cursor(im, k, x, y):
    im.alpha_composite(CUR[k], (x - HOT[k][0], y - HOT[k][1]))


def base():
    return Image.open(os.path.join(H, 'o37-base-menu.png')).convert('RGBA')


def status(im, text):
    d = ImageDraw.Draw(im)
    d.rectangle((31, 541, 769, 557), fill=(240, 240, 240))
    d.text((38, 543), text, fill=(90, 90, 90), font=ImageFont.truetype(F, 11))


def stop_button(d):
    d.rectangle((103, 55, 129, 79), fill=(255, 255, 255), outline=(150, 150, 150))
    d.line((110, 61, 122, 73), fill=(40, 40, 40), width=2)
    d.line((122, 61, 110, 73), fill=(40, 40, 40), width=2)


def panel_load():
    im = base(); d = ImageDraw.Draw(im)
    stop_button(d)
    d.rectangle((31, 84, 755, 86), fill=(225, 232, 242))          # the strip under the toolbar
    d.rectangle((300, 84, 460, 86), fill=(60, 120, 210))           # its running piece
    status(im, 'Gopher · загрузка… 12 КБ')
    put_cursor(im, 9, 430, 300)
    return im


def panel_hover():
    im = base(); d = ImageDraw.Draw(im)
    f = ImageFont.truetype(FM, 13)
    w = d.textlength('Новости: что изменилось на этой неделе', font=f)
    d.line((72, 214, 72 + w, 214), fill=LINK, width=1)
    status(im, 'gopher://localhost:38357/0/news.txt')
    put_cursor(im, 3, 150, 207)
    return im


def panel_keys():
    im = base(); d = ImageDraw.Draw(im)
    y = 223
    d.rounded_rectangle((44, y - 9, 742, y + 8), radius=3, fill=SEL, outline=SELB)
    f = ImageFont.truetype(FM, 13)
    d.text((72, y - 8), 'Архив файлов для ретрокомпьютеров', fill=LINK, font=f)
    # the folder icon again over the band
    src = base().crop((46, y - 8, 64, y + 7))
    im.alpha_composite(src, (46, y - 8))
    status(im, 'gopher://localhost:38357/1/files/ · ↑ ↓ ссылки · Enter открыть · Backspace назад')
    return im


def reload_icons():
    S = 6
    out = []
    def arc_arrow(d, cx, cy, r, a0, a1, w, col, head=True):
        d.arc((cx - r, cy - r, cx + r, cy + r), a0, a1, fill=col, width=w)
        if head:
            a = math.radians(a1)
            ex, ey = cx + r * math.cos(a), cy + r * math.sin(a)
            tx, ty = -math.sin(a), math.cos(a)                     # the direction it goes
            nx, ny = math.cos(a), math.sin(a)
            L = w * 2.2
            d.polygon([(ex + tx * L, ey + ty * L), (ex + nx * L * 0.9, ey + ny * L * 0.9), (ex - nx * L * 0.9, ey - ny * L * 0.9)], fill=col)
    col = (45, 45, 45)
    # А: one arrow round, open at the top right
    a = Image.new('RGBA', (24 * S, 24 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(a)
    arc_arrow(d, 12 * S, 12.5 * S, 7.5 * S, -40, 260, int(2.2 * S), col)
    out.append(('А', a))
    # Б: two half arrows
    b = Image.new('RGBA', (24 * S, 24 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(b)
    arc_arrow(d, 12 * S, 12 * S, 7.5 * S, 200, 330, int(2.2 * S), col)
    arc_arrow(d, 12 * S, 12 * S, 7.5 * S, 20, 150, int(2.2 * S), col)
    out.append(('Б', b))
    # В: as А, thinner, the head bigger, blue
    c = Image.new('RGBA', (24 * S, 24 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(c)
    arc_arrow(d, 12 * S, 12.5 * S, 7 * S, -60, 230, int(1.6 * S), (40, 90, 170))
    out.append(('В', c))
    return [(n, i.resize((24, 24), Image.LANCZOS)) for n, i in out]


def label(d, x, y, t, size=17):
    d.text((x, y), t, fill=(25, 25, 35), font=ImageFont.truetype(FB, size))


def note(d, x, y, t):
    d.multiline_text((x, y), t, fill=(60, 60, 70), font=ImageFont.truetype(F, 12), spacing=4)


def main():
    W = (WIN[2] - WIN[0])
    Hh = (WIN[3] - WIN[1])
    sheet = Image.new('RGBA', (2 * W + 60, 2 * Hh + 260), (236, 238, 244, 255))
    d = ImageDraw.Draw(sheet)
    P = [('1. Загрузка', panel_load(), 'Полоса под панелью бежит, пока идёт загрузка; кнопка «обновить» — «×» (стоп);\nуказатель над окном — стрелка с часиками; в строке состояния — сколько пришло.'),
         ('2. Указатель над ссылкой', panel_hover(), 'Над ссылкой — «палец», ссылка подчёркнута, её адрес — в строке состояния.\nПосле щелчка страница стоит на месте, пока не придёт новая.'),
         ('3. Клавиатура (как в Lynx)', panel_keys(), '↑ ↓ — к соседней ссылке, если она на экране, иначе листать на строку; Enter или → — открыть;\n← или Backspace — назад; PgUp / PgDn / пробел — листать; Tab тоже ходит по ссылкам.\nВыбранная ссылка — полоса; щелчок мышью её не ставит.')]
    for i, (t, im, n) in enumerate(P):
        x = 20 + (i % 2) * (W + 20)
        y = 20 + (i // 2) * (Hh + 120)
        label(d, x, y, t)
        sheet.alpha_composite(im.crop(WIN), (x, y + 28))
        note(d, x, y + 32 + Hh, n)
    x = 20 + W + 20
    y = 20 + Hh + 120
    label(d, x, y, '4. Значок «обновить»: варианты')
    base_im = base()
    for k, (n, ic) in enumerate(reload_icons() + [('сейчас', None)]):
        bx = x + 10 + k * 170
        d.text((bx, y + 40), n, fill=(25, 25, 35), font=ImageFont.truetype(FB, 14))
        if ic is None:
            big = base_im.crop((103, 55, 130, 80))
        else:
            big = Image.new('RGBA', (27, 25), (255, 255, 255, 255))
            ImageDraw.Draw(big).rectangle((0, 0, 26, 24), outline=(150, 150, 150))
            big.alpha_composite(ic, (2, 0))
        sheet.alpha_composite(big.resize((27 * 4, 25 * 4), Image.NEAREST), (bx, y + 65))
        sheet.alpha_composite(big, (bx + 40, y + 180))
    note(d, x, y + 230, 'Крупно — в 4 раза, внизу — как на экране. «Сейчас» — значок 1.0.')
    sheet.convert('RGB').save(os.path.join(H, 'o37-burrow2.png'))


main()
