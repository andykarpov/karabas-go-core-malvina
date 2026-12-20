#!/usr/bin/env python3
"""О29 sketch for approval: the pointer "busy" (the user, 2026-12-20: the sign's menu took seconds with no sign of life).
A - the hourglass of О4.5 (MV_CURSOR_WAIT, approved then, never shown by the system itself): while the window server is busy.
B - the arrow with a small hourglass (new): from a program's start (menu, Dock, Files, Programs) to its first window, at most 10 s;
the pointer works meanwhile.
    python3 docs/sketches/o29_busy.py  ->  docs/sketches/o29-busy.png"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o4_cursor as C


def start(d, fill, line):
    """the arrow, and the hourglass of WAIT at 9/16 its size below right of it"""
    C.arrow(d, fill, line)
    k, ox, oy = 0.5, 15.5, 13.5
    S = C.S
    pts = [(8, 3), (24, 3), (24, 7), (17.5, 16), (24, 25), (24, 29), (8, 29), (8, 25), (14.5, 16), (8, 7)]
    t = lambda p: [((ox + k * (x - 8)) * S, (oy + k * (y - 3)) * S) for x, y in p]
    d.polygon(t(pts), fill=fill)
    d.polygon(t([(11, 8), (21, 8), (16, 14)]), fill=line)
    d.polygon(t([(16, 20.5), (21, 26), (11, 26)]), fill=line)
    d.rectangle(t([(6.5, 2.2), (25.5, 3.6)])[0] + t([(6.5, 2.2), (25.5, 3.6)])[1], fill=line)
    d.rectangle(t([(6.5, 28.4), (25.5, 29.8)])[0] + t([(6.5, 28.4), (25.5, 29.8)])[1], fill=line)


def main():
    _, fill, line = C.STYLES[0]
    here = os.path.dirname(os.path.abspath(__file__))
    font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    sw, sb, sa = C.sprite(C.wait, fill, line), C.sprite(start, fill, line), C.sprite(C.arrow, fill, line)
    cv = Image.new('RGB', (1240, 600), (255, 255, 255))
    d = ImageDraw.Draw(cv)
    d.text((10, 8), 'О29, эскиз: указатель «занято»', font=bold, fill=(0, 0, 0))
    # the screens: the dark desktop and the light window, as in o4-cursors.png, x2
    W, H = 600, 64
    scr = np.zeros((H, W, 3), np.int32)
    scr[:, :] = C.q565((0x20, 0x30, 0x40))
    scr[:, 300:] = C.q565((240, 242, 245))
    for yy in range(10, H - 6, 9):
        scr[yy:yy + 3, 312:590] = C.q565((176, 184, 194))
    for k, s in enumerate((sa, sw, sb)):
        C.show(scr, s, 20 + k * 90, 16)
        C.show(scr, s, 330 + k * 90, 16)
    cv.paste(Image.fromarray(scr.astype(np.uint8)).resize((W * 2, H * 2), Image.NEAREST), (10, 40))
    for k, t in enumerate(('обычный', 'A: занято', 'B: запуск')):
        d.text((10 + 2 * (20 + k * 90), 40 + 2 * H + 4), t, font=font, fill=(60, 60, 60))
        d.text((10 + 2 * (330 + k * 90), 40 + 2 * H + 4), t, font=font, fill=(60, 60, 60))
    Z, y0 = 5, 210
    for k, (s, nm, hot) in enumerate(((sw, 'A: MV_CURSOR_WAIT (уже есть, О4.5)', (16, 16)), (sb, 'B: новый, только у системы', (1, 1)))):
        bg = np.zeros((32, 32, 3), np.int32)
        for j in range(32):
            for i in range(32):
                bg[j, i] = (200, 200, 200) if (i // 4 + j // 4) & 1 else (150, 165, 180)
        C.show(bg, s, 0, 0)
        z = Image.fromarray(bg.astype(np.uint8)).resize((160, 160), Image.NEAREST)
        ImageDraw.Draw(z).rectangle([hot[0] * Z, hot[1] * Z, hot[0] * Z + Z - 1, hot[1] * Z + Z - 1], outline=(230, 0, 0), width=2)
        cv.paste(z, (10 + k * 300, y0))
        d.text((10 + k * 300, y0 + 164), nm, font=font, fill=(0, 0, 0))
    notes = ['A — песочные часы: сервер окон занят (меню у знака, пока читается список программ; другие долгие дела сервера), щелчки ждут.',
             'B — стрелка с часиками: программа запускается (меню, Dock, «Файлы», «Программы»), с момента запуска до её первого окна,',
             '     но не дольше 10 с. Указатель при этом работает: можно щёлкать и запускать другое. Над окном программы, которая сама',
             '     задала свой указатель (текст, рука), — её указатель.',
             'Оба неподвижные (как утверждённые в О4.5). Красная клетка — горячая точка.']
    for i, t in enumerate(notes):
        d.text((10, 410 + i * 20), t, font=font, fill=(40, 40, 40))
    cv.crop((0, 0, 1240, 520)).save(os.path.join(here, 'o29-busy.png'))


if __name__ == '__main__':
    main()
