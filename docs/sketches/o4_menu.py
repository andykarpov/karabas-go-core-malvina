#!/usr/bin/env python3
"""О4.7 part 3 sketch for approval: menus on the one hardware layer left for them (OS-API 50).

The approved look (o4-toolkit.png, B) is a menu window with the hardware shadow. One layer is one
rectangle, so a submenu beside its menu does not fit it as drawn there:
  A: the menu and its submenu in one ARGB4444 surface (transparent around, the shadow drawn in its
     pixels): 4 bits a channel, so the gradient, the text's edges and the shadow lose shades;
  B: RGB565 with the hardware shadow, as approved; a submenu takes the menu's place ("‹" goes back).
Also: the top bar with the program's menu titles, a context menu (right button) in a window.

    python3 docs/sketches/o4_menu.py  ->  docs/sketches/o4-menu.png
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR    # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_cursor as CU   # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock as DO     # noqa: E402

W, H = 800, 600
EDIT = [('Отменить', 'Ctrl+Z', 'normal'), ('Повторить', 'Ctrl+Y', 'disabled'), None,
        ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'normal'), ('Вставить', 'Ctrl+V', 'normal'), None,
        ('Показывать сетку', '', 'checked'), ('Выделить', '>', 'hover')]
SUB = [('Всё', 'Ctrl+A', 'normal'), ('Ничего', '', 'normal'), None, ('Строку', '', 'hover'), ('Слово', '', 'normal')]
CTX = [('Копировать', 'Ctrl+C', 'hover'), ('Вставить', 'Ctrl+V', 'normal'), None, ('Очистить', '', 'normal')]


def menu_h(items):
    return sum(8 if it is None else 24 for it in items) + 8


def scene():
    b = DO.base(48, 600 - 64)
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    DO.dock(b, H - 60)
    return b


def arrow(b, x, y):
    CU.show(b, CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0)), x, y)


def screen_bar():
    """the bar with the program's menu titles; a context menu open in the focused window"""
    b = scene()
    TK.topbar(b, None, 'Терминал')
    x, y = 420, 260
    TK.menu(b, x, y, CTX, True)
    arrow(b, x + 60, y + 14)
    return b


def quant4(c):
    return (c >> 4) * 17


def screen_a():
    """the menu and the submenu in one ARGB4444 surface"""
    bg = scene()
    TK.topbar(bg, 'Правка', 'Терминал')
    mx = TK.topbar(bg.copy(), 'Правка', 'Терминал')
    full = bg.copy()
    TK.menu(full, mx, 23, EDIT, True)
    sy = 23 + 4 + 24 * 7 + 16 - 4
    sx = mx + 230 - 4
    TK.menu(full, sx, sy, SUB, True)
    out = bg.copy()
    rects = [(mx, 23, 230, menu_h(EDIT)), (sx, sy, 230, menu_h(SUB))]
    inside = np.zeros((H, W), bool)
    for x, y, w, h in rects:
        inside[y:y + h, x:x + w] = True
    diff = np.any(full != bg, axis=2)
    for yy, xx in zip(*np.nonzero(diff | inside)):
        if inside[yy, xx]:
            out[yy, xx] = [quant4(int(v)) for v in full[yy, xx]]
        else:                       # the shadow: its strength in 16 steps of black's alpha
            m = int(bg[yy, xx].max())
            st = 0 if m == 0 else 256 * (m - int(full[yy, xx].max())) // m
            a = (st * 15 + 128) // 256 * 17
            k = a + (a >> 7)
            out[yy, xx] = [(int(v) * (256 - k)) >> 8 for v in bg[yy, xx]]
    arrow(out, sx + 70, sy + 4 + 24 * 2 + 8 + 10)
    return out


def screen_b():
    """RGB565, the hardware shadow; the submenu in the menu's place"""
    b = scene()
    mx = TK.topbar(b, 'Правка', 'Терминал')
    items = [('Выделить', '', 'normal'), None] + SUB
    TK.menu(b, mx, 23, items, True)
    yy = 23 + 4
    FR.rect(b, mx + 3, yy, 224, 24, (250, 250, 251))
    FR.put(b, mark_left((90, 96, 106)), mx + 8, yy + 4)
    FR.text(b, FR.BOLD, 13, mx + 28, yy + 17, 'Выделить', (30, 34, 40))
    arrow(b, mx + 70, 23 + 4 + 24 + 8 + 24 * 2 + 8 + 10)
    return b


def mark_left(col, n=16):
    S = 8
    im = Image.new('L', (n * S, n * S), 0)
    ImageDraw.Draw(im).polygon([c * S for c in (10, 4, 5, 8, 10, 12)], fill=255)
    a = np.asarray(im.resize((n, n), Image.LANCZOS)).astype(np.int32)
    out = np.zeros((n, n, 4), np.uint8)
    out[..., :3] = col
    out[..., 3] = (a * 15 + 127) // 255 * 17
    return Image.fromarray(out, 'RGBA')


def main():
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    CW = 10 + 2 * (1040 + 20)
    canvas = Image.new('RGB', (CW, 56 + H + 40 + 2 * 360 + 130), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, часть 3, эскиз: меню на одном слое (поправка 50)', font=bold, fill=(0, 0, 0))
    d.text((10, 34), '1: строка сверху с меню программы (закрыты); контекстное меню (правая кнопка) в окне', font=ui, fill=(0, 0, 0))
    canvas.paste(Image.fromarray(screen_bar().astype(np.uint8)), (10, 56))
    crops = [('A', 'меню и подменю рядом, одна поверхность ARGB4444 (4 бита на канал), тень нарисована в ней', screen_a()),
             ('B', 'RGB565 и аппаратная тень, как утверждено; подменю встаёт на место меню, «‹» — назад', screen_b())]
    y0 = 56 + H + 30
    for k, (n, ru, s) in enumerate(crops):
        x = 10 + k * (1040 + 20)
        d.text((x, y0), '%s: %s' % (n, ru) if len(ru) < 70 else n + ':', font=ui, fill=(0, 0, 0))
        if len(ru) >= 70:
            d.text((x, y0 + 18), ru, font=ui, fill=(0, 0, 0))
        crop = Image.fromarray(s[:340, 100:620].astype(np.uint8)).resize((1040, 680), Image.NEAREST)
        canvas.paste(crop, (x, y0 + 44))
    y = y0 + 44 + 680 + 16
    notes = ['A и B — ×2, область меню. A: градиент пункта и края букв ступенями, тень 16 оттенков. B: всё как на утверждённом эскизе.',
             'Один аппаратный слой — один прямоугольник: меню рядом с подменю в него не входит без прозрачности (ARGB4444).',
             'Подсказка у значков Dock — как на эскизе Dock (жёлтая, без тени), на том же слое.']
    for i, t in enumerate(notes):
        d.text((10, y + i * 22), t, font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o4-menu.png'))


if __name__ == '__main__':
    main()
