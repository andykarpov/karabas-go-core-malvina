#!/usr/bin/env python3
"""О48, «Норка»: a file is asked about first, then downloaded with its progress seen (the user, 2026-12-23).
The base: a real frame of 1.2.1 (o48-base-file.png = o37burrow b6). Writes o48-burrow-download.png."""
import os
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.join(H, 'o48-base-file.png')
L = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'
F = lambda s, b=0: ImageFont.truetype(L % ('Bold' if b else 'Regular'), s)
W, HH = 742, 316                        # the window, cut short: under the card there is nothing
TXT, DIM, ACC, LINE = (20, 24, 34), (95, 100, 112), (58, 90, 142), (170, 174, 186)
X = 81


def window(title, status, addr='gopher://gopher.example.org/9/files/demo.zip', loading=None):
    b = Image.open(BASE).convert('RGB')
    im = Image.new('RGB', (W, HH), 'white')
    im.paste(b.crop((0, 0, W, HH - 21)), (0, 0))
    im.paste(b.crop((0, 515, W, 536)), (0, HH - 21))
    d = ImageDraw.Draw(im)
    d.rectangle((1, 1, 640, 24), fill=b.getpixel((400, 3)))
    d.text((10, 6), title, font=F(13, 1), fill='white')
    d.rectangle((203, 30, 696, 55), fill='white', outline=LINE)
    d.text((210, 36), addr, font=F(13), fill=TXT)
    d.rectangle((66, 66, 700, 260), fill='white')
    d.rectangle((2, HH - 19, 600, HH - 3), fill=b.getpixel((400, 525)))
    d.text((9, HH - 17), status, font=F(11), fill=DIM)
    if loading:                          # the reload button is a stop
        d.rectangle((75, 32, 99, 54), fill='white')
        d.line((82, 38, 92, 48), fill=TXT, width=2)
        d.line((92, 38, 82, 48), fill=TXT, width=2)
    return im, d


def sign(d, kind):
    d.rectangle((26, 80, 70, 124), fill='white')
    if kind == 'file':
        return
    c = {'ok': (74, 150, 90), 'bad': (230, 140, 30)}[kind]
    d.ellipse((28, 82, 67, 121), fill=c)
    if kind == 'ok':
        d.line((38, 102, 45, 109, 58, 94), fill='white', width=4)
    else:
        d.rectangle((46, 90, 49, 105), fill='white')
        d.rectangle((46, 109, 49, 112), fill='white')


def card(d, head, lines, y=88):
    d.text((X, y), head, font=F(15, 1), fill=TXT)
    y += 26
    for t, c in lines:
        d.text((X, y), t, font=F(13), fill=c)
        y += 19
    return y + 8


def button(d, x, y, t, main=0):
    w = int(d.textlength(t, font=F(13, main))) + 30
    d.rectangle((x, y, x + w, y + 25), fill=ACC if main else 'white', outline=(44, 68, 112) if main else LINE)
    d.text((x + 15, y + 5), t, font=F(13, main), fill='white' if main else TXT)
    return x + w + 10


def bar(d, y, a, b, w=460):
    d.rectangle((X, y, X + w, y + 13), fill='white', outline=LINE)
    d.rectangle((X + 2 + int((w - 4) * a), y + 2, X + 2 + int((w - 4) * b), y + 11), fill=ACC)


def p1():
    im, d = window('Норка — demo.zip', 'Gopher · Файл · ещё не скачан')
    im.paste(Image.open(BASE).convert('RGB').crop((26, 80, 70, 124)), (26, 80))
    y = card(d, 'demo.zip', [('Файл с gopher.example.org. Это не страница: его можно скачать на карту', TXT), ('и открыть программой машины. Размер сервер не сообщает.', TXT)])
    button(d, button(d, X, y, 'Скачать…', 1), y, 'Назад')
    return im


def p2():
    im, d = window('Норка — demo.zip', 'Gopher · загрузка: 1,4 МБ', loading=1)
    im.paste(Image.open(BASE).convert('RGB').crop((26, 80, 70, 124)), (26, 80))
    y = card(d, 'Скачивается demo.zip', [('В папку /sd2/Downloads', DIM)])
    bar(d, y, .38, .62)
    d.text((X, y + 22), 'Принято 1,4 МБ   ·   42 КБ/с   ·   0:35', font=F(13), fill=TXT)
    button(d, X, y + 50, 'Отмена')
    return im


def p3():
    im, d = window('Норка — archive.tar', 'Gemini · загрузка: 1,4 МБ из 2,2 МБ', 'gemini://gemini.example.org/archive.tar', 1)
    im.paste(Image.open(BASE).convert('RGB').crop((26, 80, 70, 124)), (26, 80))
    d.rectangle((146, 34, 192, 52), fill=im.getpixel((143, 40)))
    d.rectangle((148, 35, 188, 50), outline=(60, 140, 90)); d.text((153, 36), 'gemini', font=F(11), fill=(60, 140, 90))
    y = card(d, 'Скачивается archive.tar', [('В папку /sd2/Downloads', DIM)])
    bar(d, y, 0, .64)
    d.text((X, y + 22), 'Принято 1,4 МБ из 2,2 МБ   ·   64 %   ·   42 КБ/с   ·   осталось 0:20', font=F(13), fill=TXT)
    button(d, X, y + 50, 'Отмена')
    return im


def p4():
    im, d = window('Норка — demo.zip', 'Gopher · сохранён: /sd2/Downloads/demo.zip')
    sign(d, 'ok')
    y = card(d, 'demo.zip скачан', [('2,2 МБ за 0:53', TXT), ('/sd2/Downloads/demo.zip', DIM)])
    button(d, button(d, X, y, 'Показать в «Файлах»', 1), y, 'Назад')
    return im


def p5():
    im, d = window('Норка — demo.zip', 'Gopher · связь прервалась')
    sign(d, 'bad')
    y = card(d, 'demo.zip не скачан', [('Связь прервалась, принято 1,4 МБ. Недокачанный файл удалён.', TXT)])
    button(d, button(d, X, y, 'Попробовать ещё раз', 1), y, 'Назад')
    return im


def p6():
    im, d = window('Норка — demo.zip', 'Gopher · загрузка: 1,4 МБ', loading=1)
    im.paste(p2())
    d = ImageDraw.Draw(im)
    x, y, w, h = 170, 130, 402, 130
    d.rectangle((x + 4, y + 4, x + w + 4, y + h + 4), fill=(205, 208, 216))
    d.rectangle((x, y, x + w, y + h), fill=(246, 246, 246), outline=(44, 68, 112))
    d.rectangle((x + 1, y + 1, x + w - 1, y + 24), fill=ACC)
    d.text((x + 10, y + 5), 'demo.zip', font=F(13, 1), fill='white')
    d.ellipse((x + 20, y + 42, x + 43, y + 65), fill=(230, 160, 30))
    d.text((x + 29, y + 45), '!', font=F(15, 1), fill='white')
    d.text((x + 56, y + 40), 'Файл ещё скачивается. Прервать загрузку', font=F(13), fill=TXT)
    d.text((x + 56, y + 58), 'и уйти со страницы?', font=F(13), fill=TXT)
    button(d, x + 168, y + 92, 'Прервать')
    button(d, x + 272, y + 92, 'Остаться', 1)
    return im


def main():
    P = [('1. Щелчок по файлу: ничего не качается', p1, '«Скачать…» — обычное окно «Сохранить как»: имя уже вписано, папка — последняя выбранная.\nКартинки, как и раньше, открываются в окне сразу.'),
         ('2. Загрузка', p2, 'Gopher и Gemini не сообщают размер файла: процентов нет, кусок полосы бежит туда и обратно.\nФайл пишется сразу на карту, а не в память: нынешнего предела в 1 МБ больше нет.'),
         ('3. То же, если сервер сообщил размер', p3, 'Редкий случай: некоторые серверы Gemini добавляют размер к типу файла.'),
         ('4. Готово', p4, '«Показать в «Файлах»» открывает папку, файл в ней уже выбран.'),
         ('5. Обрыв, «Отмена» или нет места', p5, 'Недокачанный файл не остаётся. Причина названа словами; после «Отмены» — снова карточка 1.'),
         ('6. Уход со страницы во время загрузки', p6, 'Ссылка, «Назад», закладка или закрытие окна — вопрос. Загрузка одна, занимает страницу.')]
    CW, CH = W + 24, HH + 92
    s = Image.new('RGB', (2 * CW + 24, 3 * CH + 16), (236, 238, 244))
    d = ImageDraw.Draw(s)
    for i, (t, f, n) in enumerate(P):
        x, y = 24 + i % 2 * CW, 16 + i // 2 * CH
        d.text((x, y), t, font=F(17, 1), fill=(25, 25, 35))
        s.paste(f(), (x, y + 26))
        d.multiline_text((x, y + 32 + HH), n, font=F(13), fill=(60, 60, 70), spacing=3)
    s.save(os.path.join(H, 'o48-burrow-download.png'))


main()
