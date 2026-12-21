#!/usr/bin/env python3
"""О34 sketches for approval: «Программы» and «Корзина» of Files as one place over /disk and SD2, the path field showing the
place's name. Drawn over the emulator's frames of Files 0.12 (the frames: a folder given as the argument).
    python3 docs/sketches/o34_places.py <frames: prog.png games.png trash.png>  ->  docs/sketches/o34-places.png"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont
import o4_frame as FR

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = sys.argv[1]
R = ImageFont.truetype(FR.REG, 13)
B = ImageFont.truetype(FR.BOLD, 13)
S = ImageFont.truetype(FR.BOLD, 9)
TXT, DIM, WHITE = (30, 34, 40), (100, 106, 116), (255, 255, 255)
SEL = (52, 84, 140)
NEW = (200, 40, 40)
X0, ROW, Y0 = 176, 20, 128          # the list's left, a row's height, the first row's top


def fill_like(im, box, at):
    ImageDraw.Draw(im).rectangle(box, fill=im.getpixel(at))


def title(im, s):
    fill_like(im, (30, 44, 640, 62), (300, 46))
    ImageDraw.Draw(im).text((34, 46), 'Файлы — ' + s, font=B, fill=WHITE)


def path(im, s):
    d = ImageDraw.Draw(im)
    d.rectangle((241, 75, 710, 95), fill=WHITE)
    d.text((245, 77), s, font=R, fill=TXT)


def status(im, s):
    fill_like(im, (27, 495, 720, 513), (700, 504))
    ImageDraw.Draw(im).text((33, 497), s, font=R, fill=TXT)


def tag(im, row, name_x_end, sel=False):
    """the mark of a file on SD2, after its name"""
    d = ImageDraw.Draw(im)
    y = Y0 + row * ROW + 4
    x = name_x_end + 6
    w = int(d.textlength('SD2', font=S)) + 8
    d.rounded_rectangle((x, y, x + w, y + 12), 3, outline=WHITE if sel else (120, 140, 170), fill=SEL if sel else (232, 238, 248))
    d.text((x + 4, y + 1), 'SD2', font=S, fill=WHITE if sel else (60, 84, 130))


def name_end(im, row, name):
    return 203 + int(ImageDraw.Draw(im).textlength(name, font=R))


def recolor_row(im, row, to_sel, x1=696):
    y0 = Y0 + row * ROW
    px = im.load()
    bg_sel, bg = (52, 84, 140), (255, 255, 255)
    for y in range(y0, y0 + ROW):
        for x in range(X0 + 1, x1):
            p = px[x, y][:3]
            if x < 200:              # the icon stays, only its background
                if to_sel and p == bg:
                    px[x, y] = bg_sel
                elif not to_sel and sum(abs(p[i] - bg_sel[i]) for i in range(3)) < 30:
                    px[x, y] = bg
                continue
            t = sum(p) / 765
            if to_sel:               # text dark on white -> white on blue
                a = 1 - t
                px[x, y] = tuple(int(bg_sel[i] + (255 - bg_sel[i]) * a) for i in range(3))
            else:                    # white on blue -> dark on white
                a = (t * 765 - sum(bg_sel)) / (765 - sum(bg_sel))
                a = max(0, min(1, a))
                px[x, y] = tuple(int(255 - (255 - TXT[i]) * a) for i in range(3))


def note(im, xy, s):
    d = ImageDraw.Draw(im)
    d.text(xy, s, font=B, fill=NEW)


def a():
    im = Image.open(SRC + '/prog.png').convert('RGB')
    title(im, 'Программы')
    path(im, 'Программы')
    # rows: 0 Games, 9 IRC.mvx (SD2, newer), 12 Paint.mvx (SD2, over the image's)
    recolor_row(im, 0, False)
    recolor_row(im, 12, True)
    tag(im, 9, name_end(im, 9, 'IRC.mvx'))
    tag(im, 12, name_end(im, 12, 'Paint.mvx'), True)
    status(im, 'Paint.mvx — на SD2: /sd2/malvina/Programs, поверх версии из образа · 19 программ')
    return im


def b():
    im = Image.open(SRC + '/games.png').convert('RGB')
    title(im, 'Программы › Games')
    path(im, 'Программы › Games')
    # Workshop from SD2 added at its place (after TicTac: W), selected
    d = ImageDraw.Draw(im)
    recolor_row(im, 0, False, 712)
    y = Y0 + 11 * ROW
    d.rectangle((X0 + 1, y, 711, y + ROW - 1), fill=SEL)
    ic = Image.open(os.path.join(HERE, '../../sdk/ext/malvina-workshop/icon.png')).convert('RGBA').resize((14, 14))
    im.paste(ic, (182, y + 3), ic)
    d.text((203, y + 2), 'Workshop.mvx', font=R, fill=WHITE)
    d.text((537, y + 2), '98 КБ', font=R, fill=WHITE)
    d.text((590, y + 2), '21.12.2026 22:47', font=R, fill=WHITE)
    tag(im, 11, name_end(im, 11, 'Workshop.mvx'), True)
    status(im, 'Workshop.mvx — на SD2: /sd2/malvina/Programs/Games · 12 объектов')
    return im


def c():
    im = Image.open(SRC + '/trash.png').convert('RGB')
    title(im, 'Корзина')
    path(im, 'Корзина')
    tag(im, 0, name_end(im, 0, 'старая песня.mod'), True)
    status(im, 'старая песня.mod — на SD2, была в /sd2/Music · 2 объекта (1 на SD2)')
    return im


def main():
    ims = [a(), b(), c()]
    cap = ['А. «Программы»: обе папки вместе; поле пути — имя места',
           'Б. Подпапка: «Программы › Games»',
           'В. «Корзина»: обе корзины, у файлов с SD2 — пометка']
    out = Image.new('RGB', (800 * 3 + 40, 600 + 70), (245, 245, 245))
    d = ImageDraw.Draw(out)
    for k, im in enumerate(ims):
        out.paste(im, (10 + k * 810, 50))
        d.text((14 + k * 810, 16), cap[k], font=B, fill=TXT)
    d.text((14, 654), 'Пометка SD2 — файл лежит на карте; путь целиком — в нижней строке у выделенного. '
           'Напечатанный в поле «/disk/Programs» открывает только папку образа.', font=R, fill=DIM)
    out.save(os.path.join(HERE, 'o34-places.png'))


if __name__ == '__main__':
    main()
