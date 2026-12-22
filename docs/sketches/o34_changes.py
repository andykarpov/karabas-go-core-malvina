#!/usr/bin/env python3
"""О34 sketch for approval: the changelog in the Catalogue: «История изменений…» in a program's card, the window of a
program's versions, the system's releases, no connection. Drawn over the emulator's frames of the Catalogue 1.5.
    python3 docs/sketches/o34_changes.py  ->  docs/sketches/o34-changes.png"""
import os
from PIL import Image, ImageDraw, ImageFont
import o4_frame as FR

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, '../../sdk/tests')
R = ImageFont.truetype(FR.REG, 13)
R12 = ImageFont.truetype(FR.REG, 12)
B = ImageFont.truetype(FR.BOLD, 13)
S = ImageFont.truetype(FR.BOLD, 9)
TXT, DIM, WHITE, LINE = (30, 34, 40), (100, 106, 116), (255, 255, 255), (170, 176, 186)
NEW = (200, 40, 40)
U = Image.open(os.path.join(REF, 'o24cat/ref/o1.png')).convert('RGB')
BAR = U.getpixel((400, 55))             # a window's title bar
BTN = U.getpixel((600, 124))            # «Обновить всё»
BODY = U.getpixel((300, 450))


def button(d, x, y, w, s, main=False):
    d.rounded_rectangle((x, y, x + w, y + 25), 3, fill=BTN if main else (250, 250, 250), outline=(60, 80, 120) if main else LINE)
    f = B if main else R
    d.text((x + (w - d.textlength(s, font=f)) / 2, y + 5), s, font=f, fill=WHITE if main else TXT)


def tag(d, x, y, s, warm=False):
    w = d.textlength(s, font=S) + 8
    d.rounded_rectangle((x, y, x + w, y + 12), 3, outline=(210, 140, 60) if warm else (120, 140, 170), fill=(253, 240, 222) if warm else (232, 238, 248))
    d.text((x + 4, y + 1), s, font=S, fill=(170, 90, 20) if warm else (60, 84, 130))


def dialog(im, title, blocks, w=540, h=420, note=None):
    """blocks: (version, date, tag, warm, [lines]); a scroll bar when they do not fit"""
    d = ImageDraw.Draw(im, 'RGBA')
    d.rectangle((0, 24, 800, 600), fill=(0, 0, 0, 40))
    x, y = (800 - w) // 2, 60
    d.rectangle((x + 4, y + 4, x + w + 4, y + h + 4), fill=(0, 0, 0, 60))
    d.rectangle((x, y, x + w, y + h), fill=BODY, outline=(60, 70, 90))
    d.rectangle((x + 1, y + 1, x + w - 1, y + 24), fill=BAR)
    d.text((x + 9, y + 5), title, font=B, fill=WHITE)
    for a, b in ((0, 8), (8, 0)):
        d.line((x + w - 18, y + 8 + a, x + w - 10, y + 8 + b), fill=WHITE, width=2)
    lx, ly, lw, lh = x + 12, y + 36, w - 24, h - 36 - 50
    d.rectangle((lx, ly, lx + lw, ly + lh), fill=WHITE, outline=LINE)
    cy = ly + 10
    for ver, date, t, warm, lines in blocks:
        if cy > ly + lh - 20:
            break
        d.text((lx + 12, cy), ver, font=B, fill=TXT)
        vx = lx + 12 + d.textlength(ver, font=B)
        d.text((vx + 8, cy + 1), date, font=R12, fill=DIM)
        if t:
            tag(d, vx + 16 + d.textlength(date, font=R12), cy + 2, t, warm)
        cy += 20
        for s in lines:
            if cy > ly + lh - 18:
                break
            d.text((lx + 16, cy), '•', font=R, fill=DIM)
            d.text((lx + 28, cy), s, font=R12, fill=TXT)
            cy += 17
        cy += 8
    if note:
        d.text((lx + 12, ly + 12), note[0], font=B, fill=TXT)
        d.text((lx + 12, ly + 34), note[1], font=R12, fill=DIM)
    else:
        d.rectangle((lx + lw - 10, ly + 2, lx + lw - 3, ly + 120), fill=(190, 196, 206))
    if note:
        button(d, x + w - 12 - 100 - 8 - 110, y + h - 38, 110, 'Повторить')
    button(d, x + w - 12 - 100, y + h - 38, 100, 'Закрыть', True)
    return im


def card():
    im = Image.open(os.path.join(REF, 'o24cat/ref/o2.png')).convert('RGB')
    d = ImageDraw.Draw(im)
    d.rectangle((100, 476, 575, 512), fill=im.getpixel((300, 470)))
    button(d, 399, 481, 170, 'История изменений…')
    d.text((106, 448), '+ меню «Программа › История изменений…» (Ctrl+H)', font=B, fill=NEW)
    return im


PAINT = [('1.4', '21.12.2026', 'новая', True, ['Заливка не выходит за край выделения.', '«Сохранить как» помнит последнюю папку.']),
         ('1.3', '20.12.2026', 'установлена', False, ['Украинский язык.', 'Кисть 1 точка рисует без разрывов.']),
         ('1.2', '20.12.2026', None, False, ['Тексты на английском и русском.']),
         ('1.1', '19.12.2026', None, False, ['Рисунки BMP.', 'Отмена до 8 шагов.']),
         ('1.0', '17.12.2026', None, False, ['Первая версия в каталоге.'])]
OS = [('0.12', '21.12.2026', 'работает', False, ['Украинский и два шуточных языка.', 'Своё зеркало каталога программ.']),
      ('0.11', '21.12.2026', None, False, ['Система обновляется по сети.', 'Окна «О программе» одного вида.']),
      ('0.10', '21.12.2026', None, False, ['Новый вид, выключение, безопасный режим.']),
      ('0.9', '21.12.2026', None, False, ['Программы, открытые при запуске.']),
      ('0.8', '21.12.2026', None, False, ['Геймпады, USB MIDI, светодиодная матрица.']),
      ('0.7', '20.12.2026', None, False, ['Настройки и программы на SD2, каталог программ.'])]


def main():
    base = lambda: Image.open(os.path.join(REF, 'o24cat/ref/o2.png')).convert('RGB')
    shots = [('Карточка: кнопка «История изменений…»', card()),
             ('Окно истории программы (свежие сверху)', dialog(base(), 'История изменений — Рисовалка', PAINT)),
             ('Строка Malvina: выпуски системы', dialog(base(), 'История изменений — Malvina', OS)),
             ('Нет связи и нет сохранённой', dialog(base(), 'История изменений — Рисовалка', [], note=('История не загрузилась: нет связи.', 'Она скачивается с сервера каталога, когда её открывают; потом хранится на SD2.')))]
    out = Image.new('RGB', (800 * 2 + 30, (600 + 40) * 2 + 20), (245, 245, 245))
    d = ImageDraw.Draw(out)
    for k, (cap, im) in enumerate(shots):
        x, y = 10 + (k % 2) * 810, 10 + (k // 2) * 650
        d.text((x, y), cap, font=B, fill=TXT)
        out.paste(im, (x, y + 30))
    out.save(os.path.join(HERE, 'o34-changes.png'))


if __name__ == '__main__':
    main()
