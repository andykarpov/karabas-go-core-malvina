#!/usr/bin/env python3
"""О59, «Норка»: web pages (http, https) and modern sites through a gateway (the user, 2026-12-25).
The bases: a real frame (tests/o37burrow/ref/b7.png), karabas.uk drawn by Chromium at 726 x 454 (o59-base-site.png).
Writes o59-web.png."""
import os
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
BASE = Image.open(os.path.join(H, '../../sdk/tests/o37burrow/ref/b7.png')).convert('RGB')
SITE = Image.open(os.path.join(H, 'o59-base-site.png')).convert('RGB')
L = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'
F = lambda s, b=0: ImageFont.truetype(L % ('Bold' if b else 'Regular'), s)
W, HH = BASE.size                       # 742 x 536; the page: x 1..726, y 61..514
TXT, DIM, LINK, LINE, ACC = (30, 34, 40), (96, 104, 116), (40, 80, 160), (184, 190, 200), (60, 90, 140)
WEB, GATE = (40, 110, 150), (150, 90, 30)


def window(title, addr, badge, col, status, clean=True):
    im = BASE.copy()
    d = ImageDraw.Draw(im)
    d.rectangle((2, 2, 640, 24), fill=im.getpixel((500, 12)))
    d.text((10, 6), title, font=F(13, 1), fill='white')
    d.rectangle((136, 28, 200, 58), fill=im.getpixel((138, 30)))
    w = int(d.textlength(badge, font=F(11)))
    x0 = 199 - w - 10
    d.rectangle((x0, 35, x0 + w + 8, 50), outline=col, fill='white')
    d.text((x0 + 4, 36), badge, font=F(11), fill=col)
    d.rectangle((203, 30, 696, 55), fill='white', outline=LINE)
    d.text((210, 35), addr, font=F(13), fill=TXT)
    if clean:
        d.rectangle((1, 61, 726, 514), fill='white')
    d.rectangle((2, 517, 720, 533), fill=im.getpixel((600, 525)))
    d.text((9, 518), status, font=F(11), fill=DIM)
    return im, d


def flow(d, x, y, right, parts, size=13, lh=19):
    """words of (text, kind) wrapped; kind: '' plain, 'b' bold, 'a' a link"""
    x0 = x
    for t, k in parts:
        f = F(size, k == 'b')
        for word in t.replace(' ', ' \0').split('\0'):
            w = d.textlength(word, font=f)
            if x + d.textlength(word.rstrip(), font=f) > right:
                x, y = x0, y + lh
            d.text((x, y), word, font=f, fill=LINK if k == 'a' else TXT)
            if k == 'a':
                d.line((x, y + 14, x + w, y + 14), fill=LINK)
            x += w
    return y + lh


def button(d, x, y, t, main=0):
    w = int(d.textlength(t, font=F(13, main))) + 30
    d.rectangle((x, y, x + w, y + 25), fill=ACC if main else 'white', outline=(44, 68, 112) if main else LINE)
    d.text((x + 15, y + 5), t, font=F(13, main), fill='white' if main else TXT)
    return x + w + 10


def page():
    im, d = window('Норка — Клуб старых машин', 'http://club.example.org/', 'http', WEB, 'HTTP · 6 КБ · картинок: 1 из 2')
    d.text((17, 76), 'Клуб старых машин', font=F(18, 1), fill=TXT)
    y = flow(d, 17, 106, 480, [('Здесь собираются те, кто ', ''), ('чинит и собирает', 'b'), (' компьютеры прошлого века. Начните с ', ''),
             ('правил клуба', 'a'), (', потом загляните в ', ''), ('архив схем', 'a'), (' или в ', ''), ('список встреч', 'a'), ('.', '')])
    d.text((17, y + 8), 'Что нового', font=F(15, 1), fill=TXT)
    y += 32
    for p in ([('Блок питания: ', 'b'), ('как проверить', 'a'), (' перед первым включением', '')],
              [('Дисководы: ', 'b'), ('чистка головок', 'a'), (' и ', ''), ('смазка', 'a')],
              [('Встреча в субботу, ', ''), ('адрес и время', 'a')]):
        d.ellipse((24, y + 6, 27, y + 9), fill=TXT)
        y = flow(d, 37, y, 480, p)
    thumb = SITE.resize((218, 136), Image.LANCZOS)
    im.paste(thumb, (496, 80))
    d.rectangle((495, 79, 714, 216), outline=LINE)
    d.rectangle((496, 226, 713, 286), outline=LINE)
    d.text((506, 236), 'Плата в сборе', font=F(13), fill=TXT)
    d.text((506, 256), 'JPEG, 84 КБ — показать', font=F(11), fill=LINK)
    y = 300
    d.line((17, y, 712, y), fill=LINE)
    d.text((17, y + 14), 'Поиск по сайту', font=F(15, 1), fill=TXT)
    d.rectangle((17, y + 42, 330, y + 66), outline=LINE)
    d.text((24, y + 47), 'лента для принтера', font=F(13), fill=TXT)
    button(d, 340, y + 42, 'Найти')
    return im


def ask():
    im, d = window('Норка — современный сайт', 'https://news.example.org/', 'https', WEB, 'Страница почти пуста без скриптов')
    d.ellipse((28, 82, 67, 121), fill=(224, 138, 30))
    d.rectangle((46, 90, 49, 105), fill='white')
    d.rectangle((46, 109, 49, 112), fill='white')
    d.text((81, 84), 'Этот сайт «Норка» сама не покажет', font=F(15, 1), fill=TXT)
    y = flow(d, 81, 110, 690, [('Страница собирается скриптами. Её может открыть шлюз: он загрузит сайт у себя и пришлёт текст или готовую картинку.', '')])
    y = flow(d, 81, y + 6, 690, [('Шлюз видит адреса и всё, что вы вводите на таких страницах. Пароли через него не вводите.', '')])
    x = button(d, 81, y + 12, 'Текстом', 1)
    x = button(d, x, y + 12, 'Картинкой')
    button(d, x, y + 12, 'Показать как есть')
    d.rectangle((81, y + 56, 94, y + 69), outline=LINE, fill='white')
    d.text((102, y + 55), 'Запомнить для этого сайта', font=F(13), fill=TXT)
    return im


def gate_text():
    im, d = window('Норка — Karabas', 'https://karabas.uk/', 'текст', GATE, 'Шлюз, текстом · 4 КБ · F6 — картинкой')
    d.text((17, 76), 'Большая статья с современного сайта', font=F(18, 1), fill=TXT)
    y = flow(d, 17, 108, 700, [('Шлюз оставил от страницы главное: заголовки, абзацы, списки, ', ''), ('ссылки', 'a'),
             (' и адреса картинок. Меню, реклама и всплывающие окна отброшены. Дальше «Норка» рисует это сама, как любую простую страницу: '
              'своим шрифтом, с прокруткой, выделением ссылок с клавиатуры и тёмной темой.', '')])
    y = flow(d, 17, y + 10, 700, [('Ссылки ведут снова через шлюз: ', ''), ('следующая статья', 'a'), (', ', ''), ('раздел', 'a'), (', ', ''), ('поиск', 'a'), ('.', '')])
    return im


def gate_pic():
    im, d = window('Норка — Karabas', 'https://karabas.uk/', 'шлюз', GATE, 'Шлюз, картинкой · F6 — текстом', clean=False)
    im.paste(SITE.crop((0, 0, 726, 454)), (1, 61))
    return im


P = [('1. Простой сайт: «Норка» разбирает сама', page(),
      'Ссылки и жирный — внутри абзаца, поля и кнопки форм. Мелкие картинки грузятся после текста, большие — по щелчку.'),
     ('2. Сайт, которому нужны скрипты', ask(), 'Вопрос один раз на сайт. Без шлюза остаётся «Показать как есть».'),
     ('3. Через шлюз — текстом', gate_text(), 'Сервер присылает упрощённый HTML, рисует «Норка».'),
     ('4. Через шлюз — картинкой', gate_pic(), 'Сервер рисует сайт в Chromium; щелчки, прокрутка и ввод уходят на сервер.')]
sheet = Image.new('RGB', (2 * W + 60, 2 * (HH + 76) + 20), (236, 238, 244))
d = ImageDraw.Draw(sheet)
for i, (t, im, n) in enumerate(P):
    x, y = 20 + (i % 2) * (W + 20), 16 + (i // 2) * (HH + 76)
    d.text((x, y), t, font=F(17, 1), fill=(25, 25, 35))
    sheet.paste(im, (x, y + 26))
    d.text((x, y + 32 + HH), n, font=F(12), fill=(60, 60, 70))
sheet.save(os.path.join(H, 'o59-web.png'))
