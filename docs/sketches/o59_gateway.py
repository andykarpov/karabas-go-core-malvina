#!/usr/bin/env python3
"""О59.3, «Норка»: the window for the gateway's address (the user, 2026-12-25: a sketch before the code).
The bases: real frames of tests/o37burrow/ref (g1, p1: the page; p5: a dialog). Writes o59-gateway.png."""
import os
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
R = os.path.join(H, '../../sdk/tests/o37burrow/ref/')
G1, P5 = (Image.open(R + n).convert('RGB') for n in ('g1.png', 'p5.png'))
L = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'
F = lambda s, b=0: ImageFont.truetype(L % ('Bold' if b else 'Regular'), s)
W, HH = G1.size
TXT, DIM, LINE, ACC = (30, 34, 40), (96, 104, 116), (184, 190, 200), (60, 90, 140)
OK, BAD = (74, 150, 90), (190, 60, 50)
DW, DH = 462, 236


def button(d, x, y, t, main=0, w=0):
    tw = int(d.textlength(t, font=F(13, main)))
    w = w or tw + 30
    d.rectangle((x, y, x + w, y + 25), fill=ACC if main else 'white', outline=(44, 68, 112) if main else LINE)
    d.text((x + (w - tw) // 2, y + 5), t, font=F(13, main), fill='white' if main else TXT)
    return x + w + 10


def page():
    im = G1.copy()
    d = ImageDraw.Draw(im)
    d.rectangle((203, 30, 696, 55), fill='white', outline=LINE)
    d.text((210, 35), 'https://news.example.org/', font=F(13), fill=TXT)
    return im, d


def dialog(addr, say=None, col=None, sub=''):
    im, _ = page()
    x, y = (W - DW) // 2, 120
    sh = Image.new('L', (W, HH), 0)
    ImageDraw.Draw(sh).rectangle((x + 5, y + 5, x + DW + 4, y + DH + 4), fill=90)
    im.paste((0, 0, 0), (0, 0), sh)
    bg = P5.getpixel((20, 150))
    dl = Image.new('RGB', (DW, DH), bg)
    dl.paste(P5.crop((0, 0, 200, 25)), (0, 0))                          # the real title bar, stretched
    dl.paste(P5.crop((200, 0, 201, 25)).resize((DW - 230, 25)), (200, 0))
    dl.paste(P5.crop((P5.width - 30, 0, P5.width, 25)), (DW - 30, 0))
    d = ImageDraw.Draw(dl)
    for yy in range(2, 24):
        d.line((4, yy, DW - 32, yy), fill=P5.getpixel((300, yy)))
    d.rectangle((0, 0, DW - 1, DH - 1), outline=P5.getpixel((0, 100)))
    d.text((10, 6), 'Шлюз', font=F(13, 1), fill='white')
    d.text((15, 40), 'Адрес шлюза в домашней сети:', font=F(13), fill=TXT)
    d.rectangle((15, 62, 330, 87), fill='white', outline=ACC)
    d.text((22, 67), addr or '192.168.1.5:8059', font=F(13), fill=TXT if addr else (160, 166, 176))
    if addr:
        e = 23 + int(d.textlength(addr, font=F(13)))
        d.line((e, 66, e, 82), fill=TXT)
    button(d, 340, 62, 'Проверить', w=107)
    if say:
        d.ellipse((16, 101, 25, 110), fill=col)
        d.text((33, 98), say, font=F(13, 1), fill=col)
        d.text((33, 117), sub, font=F(13), fill=TXT)
    else:
        d.text((15, 98), 'Шлюз — программа gate.py на вашем компьютере: она открывает', font=F(13), fill=DIM)
        d.text((15, 117), 'современные сайты и присылает их текстом или картинкой.', font=F(13), fill=DIM)
    d.text((15, 152), 'Пустое поле — без шлюза.', font=F(13), fill=DIM)
    button(d, DW - 15 - 100, DH - 41, 'OK', 1, 100)
    button(d, DW - 15 - 210, DH - 41, 'Отмена', 0, 100)
    im.paste(dl, (x, y))
    return im


def ask():
    im, d = page()
    d.rectangle((78, 108, 725, 300), fill='white')
    d.text((81, 113), 'Страница собирается скриптами, а «Норка» их не выполняет. Без них она почти пуста.', font=F(13), fill=TXT)
    d.text((81, 132), 'Такие сайты открывает шлюз — программа на вашем компьютере.', font=F(13), fill=TXT)
    x = button(d, 81, 166, 'Указать шлюз…', 1)
    button(d, x, 166, 'Показать как есть')
    return im


P = [('1. «Вид → Шлюз…»: адреса ещё нет', dialog(''), 'Достаточно «192.168.1.5:8059»; «http://» и порт 8059 «Норка» допишет сама.'),
     ('2. «Проверить»: шлюз отвечает', dialog('192.168.1.5', 'Шлюз отвечает', OK, 'Страницы — текстом и картинкой: Chrome есть.'), 'Без Chrome: «Страницы — только текстом: Chrome нет».'),
     ('3. «Проверить»: не отвечает', dialog('192.168.1.7', 'Шлюз не отвечает', BAD, 'Запущена ли gate.py? Верен ли адрес?'), 'OK сохраняет адрес и так: компьютер может быть просто выключен.'),
     ('4. Сайт на скриптах, шлюза нет', ask(), 'Сейчас здесь только «Показать как есть». Кнопка открывает то же окно; после OK — «Текстом» и «Картинкой».')]
sheet = Image.new('RGB', (2 * W + 60, 2 * (HH + 76) + 20), (236, 238, 244))
d = ImageDraw.Draw(sheet)
for i, (t, im, n) in enumerate(P):
    x, y = 20 + (i % 2) * (W + 20), 16 + (i // 2) * (HH + 76)
    d.text((x, y), t, font=F(17, 1), fill=(25, 25, 35))
    sheet.paste(im, (x, y + 26))
    d.text((x, y + 32 + HH), n, font=F(12), fill=(60, 60, 70))
sheet.save(os.path.join(H, 'o59-gateway.png'))
