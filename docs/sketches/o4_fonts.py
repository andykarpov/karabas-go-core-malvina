#!/usr/bin/env python3
"""О4.6 sketch for approval: the system fonts as the machine will draw them.

Each glyph is rendered by FreeType on the PC (as the font files will be made), cut to A4 (16 levels of
coverage) and mixed into RGB565 by the blitter's GLYPH formula (mix by a4 * 17); glyphs are placed at
their whole-pixel advances, no kerning (as mv_text will). Part 1: three families side by side; part 2:
the sizes and styles proposed for the system set (the family of part 1 to be chosen).

    python3 docs/sketches/o4_fonts.py  ->  docs/sketches/o4-fonts.png
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

D = '/usr/share/fonts/truetype/'
FAM = [
    ('DejaVu Sans', D + 'dejavu/DejaVuSans.ttf', D + 'dejavu/DejaVuSans-Bold.ttf', D + 'dejavu/DejaVuSans-Oblique.ttf', D + 'dejavu/DejaVuSansMono.ttf', 'DejaVu Sans Mono'),
    ('Noto Sans', D + 'noto/NotoSans-Regular.ttf', D + 'noto/NotoSans-Bold.ttf', D + 'noto/NotoSans-Italic.ttf', D + 'noto/NotoSansMono-Regular.ttf', 'Noto Sans Mono'),
    ('Liberation Sans', D + 'liberation/LiberationSans-Regular.ttf', D + 'liberation/LiberationSans-Bold.ttf', D + 'liberation/LiberationSans-Italic.ttf', D + 'liberation/LiberationMono-Regular.ttf', 'Liberation Mono'),
]
TEXT = 'Файл  Правка  Вид — Окно «Малвина» 12:45, ёж; The quick brown fox 0123456789'
MONO = 'C:\\> dir /w   Ёлка.txt   1 234 байт   {}[]()<>|=+-*/%&#@!?'


def q565(c):
    r, g, b = c
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return np.array([r5 << 3 | r5 >> 2, g6 << 2 | g6 >> 4, b5 << 3 | b5 >> 2])


def text(buf, ttf, px, x, y, s, col):
    """y: the baseline; returns the advance"""
    f = ImageFont.truetype(ttf, px)
    asc, _ = f.getmetrics()
    c = q565(col)
    x0 = x
    for ch in s:
        box = f.getbbox(ch)
        w, h = box[2] - box[0], box[3] - box[1]
        if w > 0 and h > 0:
            im = Image.new('L', (w, h), 0)
            ImageDraw.Draw(im).text((-box[0], -box[1]), ch, font=f, fill=255)
            a = (np.asarray(im).astype(np.int32) * 15 + 127) // 255 * 17
            gx, gy = x + box[0], y - asc + box[1]
            for j in range(h):
                for i in range(w):
                    if a[j, i] and 0 <= gy + j < buf.shape[0] and 0 <= gx + i < buf.shape[1]:
                        k = a[j, i] + (a[j, i] >> 7)
                        under = buf[gy + j, gx + i]
                        buf[gy + j, gx + i] = (c * k + under * (256 - k)) >> 8
        x += round(f.getlength(ch))
    return x - x0


def panel(w, h, bg):
    b = np.zeros((h, w, 3), np.int32)
    b[:, :] = q565(bg)
    return b


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ui = ImageFont.truetype(D + 'dejavu/DejaVuSans.ttf', 15)
    bold = ImageFont.truetype(D + 'dejavu/DejaVuSans-Bold.ttf', 17)
    W = 1240
    parts = []

    # part 1: families
    for name, reg, bd, it, mono, mname in FAM:
        p = panel(W, 150, (240, 242, 245))
        p[:30, :] = q565((60, 90, 140))                      # a title bar
        text(p, bd, 13, 10, 20, name + ' — заголовок окна, жирный 13', (255, 255, 255))
        text(p, reg, 13, 10, 52, TEXT + '   (13)', (32, 32, 32))
        text(p, reg, 16, 10, 78, TEXT[:46] + '   (16)', (32, 32, 32))
        text(p, it, 13, 10, 102, 'Наклонный 13: примечание, подсказка — hint text', (32, 32, 32))
        text(p, mono, 13, 10, 130, MONO + '   ' + mname + ' 13', (32, 32, 32))
        parts.append(('Семейство: ' + name, p))

    # part 2: the size ladder of the first family (the current one)
    name, reg, bd, it, mono, mname = FAM[0]
    p = panel(W, 330, (240, 242, 245))
    y = 18
    for px in (10, 11, 12, 13, 14, 16, 18, 20, 24):
        text(p, reg, px, 10, y, '%d px: Окно «Малвина» — The quick brown fox' % px, (32, 32, 32))
        text(p, bd, px, 640, y, 'жирный %d' % px, (32, 32, 32))
        text(p, it, px, 820, y, 'наклонный %d' % px, (32, 32, 32))
        y += px + 12
    for px in (13, 16):
        text(p, mono, px, 10, y + 4, MONO + '   mono %d' % px, (32, 32, 32))
        y += px + 10
    parts.append(('Размеры (на примере DejaVu): 10, 11, 12, 13, 14, 16, 18, 20, 24; обычный, жирный, наклонный; моноширинный 13 и 16', p))

    # dark: white text on the desktop colour
    p = panel(W, 60, (0x20, 0x30, 0x40))
    xx = 10
    for name, reg, bd, it, mono, mname in FAM:
        xx += text(p, reg, 13, xx, 24, name + ': Рабочий стол  ', (230, 235, 240))
    xx = 10
    for name, reg, bd, it, mono, mname in FAM:
        xx += text(p, bd, 13, xx, 48, name + ' bold: Корзина  ', (230, 235, 240))
    parts.append(('Светлый текст на тёмном столе, 13', p))

    zoom_src = parts[0][1][36:110, 10:330]
    hh = sum(p.shape[0] + 34 for _, p in parts) + 60 + zoom_src.shape[0] * 3 + 100
    canvas = Image.new('RGB', (W + 20, hh), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.6, эскиз: системные шрифты, как их нарисует машина (A4, 16 уровней, RGB565, без кернинга)', font=bold, fill=(0, 0, 0))
    y = 40
    for title, p in parts:
        d.text((10, y), title, font=ui, fill=(0, 0, 0))
        canvas.paste(Image.fromarray(p.astype(np.uint8)), (10, y + 22))
        y += p.shape[0] + 34
    d.text((10, y), '×3: DejaVu Sans 13 и 16 (видно сглаживание 16 уровнями)', font=ui, fill=(0, 0, 0))
    z = Image.fromarray(zoom_src.astype(np.uint8)).resize((zoom_src.shape[1] * 3, zoom_src.shape[0] * 3), Image.NEAREST)
    canvas.paste(z, (10, y + 22))
    y += z.size[1] + 30
    notes = ['Выбрать: семейство для интерфейса (DejaVu — то, что сейчас в SDK; Noto; Liberation) и моноширинное к нему;',
             'набор размеров и начертаний. Остальное — на ПК тем же генератором, когда понадобится.']
    for i, t in enumerate(notes):
        d.text((10, y + i * 20), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(here, 'o4-fonts.png'))


if __name__ == '__main__':
    main()
