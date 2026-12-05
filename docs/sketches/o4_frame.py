#!/usr/bin/env python3
"""О4.7 sketch for approval: the window frame and title bar (MV_WIN_DECOR), three styles.

The screen as the machine will show it: RGB565, text in Liberation Sans Bold 13 cut to A4 and mixed by the
blitter's GLYPH formula (as docs/sketches/o4_fonts.py), the approved window shadow (o4_shadow.py: offset
4, 6, the hardware table), the approved arrow cursor (o4_cursor.py, style A). The buttons are drawn 8 times
larger and scaled down (smooth edges), as they would be stored. For each style: two windows on the
desktop (the front one focused), the title bar x3, the buttons in their states x3.

    python3 docs/sketches/o4_frame.py  ->  docs/sketches/o4-frame.png
    python3 docs/sketches/o4_frame.py --c sdk/os/wm/frame.h  ->  style B (approved) for wm (committed)
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_shadow as SH   # noqa: E402
import o4_cursor as CU   # noqa: E402

L = '/usr/share/fonts/truetype/liberation/'
BOLD, REG = L + 'LiberationSans-Bold.ttf', L + 'LiberationSans-Regular.ttf'
DESK = (0x20, 0x30, 0x40)
TB = 24                                    # the title bar's height


def q(c):
    return SH.q565(c)


def text(buf, ttf, px, x, y, s, col):
    f = ImageFont.truetype(ttf, px)
    asc, _ = f.getmetrics()
    c = np.array(q(col))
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
                        buf[gy + j, gx + i] = (c * k + buf[gy + j, gx + i] * (256 - k)) >> 8
        x += round(f.getlength(ch))
    return x - x0


def width(ttf, px, s):
    f = ImageFont.truetype(ttf, px)
    return sum(round(f.getlength(ch)) for ch in s)


def icon(kind, col, size=16):
    """a button's glyph, 8x supersampled: RGBA"""
    S = 8
    big = Image.new('RGBA', (size * S, size * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    c = tuple(col) + (255,)
    lw = int(1.4 * S)
    m = 4.5 * S
    e = size * S - m
    if kind == 'close':
        d.line([(m, m), (e, e)], fill=c, width=lw)
        d.line([(m, e), (e, m)], fill=c, width=lw)
    elif kind == 'min':
        d.rectangle([m, e - lw, e, e], fill=c)
    elif kind == 'max':
        d.rectangle([m, m, e, e], outline=c, width=lw)
        d.rectangle([m, m, e, m + 2 * lw], fill=c)
    return big.resize((size, size), Image.LANCZOS)


def put(buf, im, x, y):
    a = np.asarray(im).astype(np.int32)
    al = a[..., 3]
    for j in range(a.shape[0]):
        for i in range(a.shape[1]):
            k = al[j, i] // 17 * 17
            if k and 0 <= y + j < buf.shape[0] and 0 <= x + i < buf.shape[1]:
                k += k >> 7
                buf[y + j, x + i] = (np.array(q(tuple(a[j, i, :3]))) * k + buf[y + j, x + i] * (256 - k)) >> 8


def rect(buf, x, y, w, h, col):
    buf[max(0, y):y + h, max(0, x):x + w] = q(col)


STYLES = [
    dict(name='A', ru='светлый: серый заголовок, тёмный текст, значки справа',
         bar=(226, 230, 236), bar_off=(240, 241, 243), text=(30, 34, 40), text_off=(140, 144, 150),
         border=(120, 128, 140), border_off=(170, 174, 180), icon=(60, 66, 74), icon_off=(150, 154, 160),
         hover=(205, 211, 219), close_hover=(220, 60, 50), sep=(200, 205, 212), align='left'),
    dict(name='B', ru='цветной: синий заголовок у окна в фокусе, серый у остальных, белый текст',
         bar=(60, 90, 140), bar_off=(150, 156, 166), text=(255, 255, 255), text_off=(232, 234, 238),
         border=(44, 68, 108), border_off=(126, 132, 142), icon=(255, 255, 255), icon_off=(232, 234, 238),
         hover=(84, 116, 170), close_hover=(220, 60, 50), sep=None, align='left'),
    dict(name='C', ru='тёмный: графитовый заголовок, светлый текст по центру, цветная полоска фокуса',
         bar=(52, 56, 64), bar_off=(78, 82, 90), text=(236, 238, 242), text_off=(150, 154, 160),
         border=(36, 40, 46), border_off=(70, 74, 80), icon=(220, 224, 230), icon_off=(140, 144, 150),
         hover=(78, 84, 96), close_hover=(220, 60, 50), sep=None, align='center', accent=(70, 140, 230)),
]


def window(buf, st, x, y, w, h, title, focus, hover=None, buttons=('min', 'max', 'close')):
    """outer rectangle x, y, w, h: 1-pixel border, the title bar, the content"""
    g = lambda k: st[k] if focus else st[k + '_off']
    rect(buf, x, y, w, h, g('border'))
    rect(buf, x + 1, y + 1, w - 2, TB, g('bar'))
    if st.get('accent') and focus:
        rect(buf, x + 1, y + 1, w - 2, 2, st['accent'])
    if st.get('sep'):
        rect(buf, x + 1, y + 1 + TB, w - 2, 1, st['sep'])
    # the content: a light page with lines of text
    cy = y + 1 + TB + (1 if st.get('sep') else 0)
    rect(buf, x + 1, cy, w - 2, h - (cy - y) - 1, (247, 247, 247))
    for k, ln in enumerate(['Файл. Правка. Вид — строка текста окна, 13 px', 'Вторая строка: The quick brown fox',
                            'Третья строка содержимого', 'и ещё одна']):
        if cy + 22 + 20 * k < y + h - 6:
            text(buf, REG, 13, x + 12, cy + 22 + 20 * k, ln, (40, 40, 40))
    # buttons on the right: minimise, maximise, close; 24 x 24 each
    bx = x + w - 1 - len(buttons) * TB
    for i, kind in enumerate(buttons):
        if hover == kind:
            rect(buf, bx + i * TB, y + 1, TB, TB, st['close_hover'] if kind == 'close' else st['hover'])
        col = (255, 255, 255) if hover == 'close' and kind == 'close' else g('icon')
        put(buf, icon(kind, col), bx + i * TB + 4, y + 1 + 4)
    tw = width(BOLD, 13, title)
    tx = x + 10 if st['align'] == 'left' else x + (w - tw) // 2
    tx = min(tx, bx - 8 - tw) if st['align'] == 'center' else tx
    text(buf, BOLD, 13, tx, y + 1 + 17, title, g('text'))


def shadow(buf, r):
    win = {'r': r}
    x0, y0, w, h = r
    for yy in range(y0, min(buf.shape[0], y0 + h + 12)):
        for xx in range(x0, min(buf.shape[1], x0 + w + 10)):
            if SH.covers(win, xx, yy):
                s = SH.strength(win, xx, yy)
                if s:
                    buf[yy, xx] = q(tuple(int(SH.darken(int(v), s)) for v in buf[yy, xx]))


def scene(st):
    W, H = 600, 330
    b = np.zeros((H, W, 3), np.int32)
    b[:, :] = q(DESK)
    back, front = (30, 24, 330, 200), (210, 110, 360, 200)
    shadow(b, back)
    window(b, st, *back, 'Документы — окно не в фокусе', False)
    shadow(b, front)
    window(b, st, *front, 'Окно «Малвина» в фокусе', True, hover='close')
    arrow = CU.sprite(CU.SHAPES[0][2], (255, 255, 255), (0, 0, 0))
    CU.show(b, arrow, front[0] + front[2] - 1 - 12, front[1] + 12)
    return b


def states(st):
    """the buttons: normal, hover, pressed (darker hover), not focused"""
    W, H = 600, 34
    b = np.zeros((H, W, 3), np.int32)
    b[:, :] = (255, 255, 255)
    x = 6
    for label, focus, hv in (('обычные', True, None), ('над «свернуть»', True, 'min'), ('над «закрыть»', True, 'close'), ('не в фокусе', False, None)):
        window(b, st, x, 4, 140, 30, '', focus, hover=hv)
        x += 148
    return b


def emit_c(path):
    """style B: the colours (RGB888, the server mixes as gfx does) and the three button glyphs as A4 masks"""
    st = STYLES[1]
    out = ['/* generated by docs/sketches/o4_frame.py --c (the approved sketch, style B): do not edit.',
           ' * The title bar TB high, a 1-pixel border; the buttons TB x TB at the right: minimise, maximise, close;',
           ' * their glyphs 16 x 16 A4 (8 bytes a row, the left pixel in the high nibble), drawn at (+4, +4). */',
           '#define DECO_TB %d' % TB]
    for k in ('bar', 'bar_off', 'text', 'text_off', 'border', 'border_off', 'icon', 'icon_off', 'hover', 'close_hover'):
        out.append('#define DECO_%s 0xFF%02X%02X%02Xu' % ((k.upper(),) + tuple(st[k])))
    out.append('static const uint8_t deco_icon[3][16 * 8] = {')
    for kind in ('min', 'max', 'close'):
        a = np.asarray(icon(kind, (255, 255, 255)))[..., 3].astype(np.int32) // 17
        b = [int(a[j, i]) << 4 | int(a[j, i + 1]) for j in range(16) for i in range(0, 16, 2)]
        out.append('\t{ /* %s */' % kind)
        for j in range(16):
            out.append('\t\t' + ', '.join('0x%02X' % v for v in b[j * 8:(j + 1) * 8]) + ',')
        out.append('\t},')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
        return
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    blocks = []
    for st in STYLES:
        sc = scene(st)
        zoom = sc[110:110 + 30, 210 + 360 - 200:210 + 360 + 6]
        blocks.append((st, sc, zoom, states(st)))
    CW = 1240
    hh = 50 + sum(sc.shape[0] + 70 for _, sc, _, _ in blocks) + 140
    canvas = Image.new('RGB', (CW, hh), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: рамка и заголовок окна (MV_WIN_DECOR), три стиля', font=bold, fill=(0, 0, 0))
    y = 42
    for st, sc, zoom, stt in blocks:
        d.text((10, y), 'Стиль %s: %s' % (st['name'], st['ru']), font=bold, fill=(0, 0, 0))
        y += 26
        canvas.paste(Image.fromarray(sc.astype(np.uint8)), (10, y))
        z = Image.fromarray(zoom.astype(np.uint8))
        z = z.resize((z.size[0] * 3, z.size[1] * 3), Image.NEAREST)
        canvas.paste(z, (620, y))
        d.text((620, y + z.size[1] + 4), '×3: правый край заголовка, курсор над «закрыть»', font=ui, fill=(60, 60, 60))
        s3 = Image.fromarray(stt.astype(np.uint8))
        canvas.paste(s3.resize((s3.size[0], s3.size[1])), (620, y + z.size[1] + 30))
        d.text((620, y + z.size[1] + 68), 'кнопки: обычные · над «свернуть» · над «закрыть» · окно не в фокусе', font=ui, fill=(60, 60, 60))
        y += sc.shape[0] + 44
    notes = ['Общее: заголовок 24 px, рамка 1 px, кнопки 24×24 справа (свернуть, развернуть, закрыть), название — Liberation Sans Bold 13.',
             'Тень и курсор — утверждённые. Тащить окно — за заголовок (и по-прежнему Alt + левая кнопка в любом месте).',
             'Размер (MV_WIN_RESIZE) — за край рамки: курсоры SIZE_H / SIZE_V уже есть; угол — оба сразу (нужен ли курсор-диагональ?).',
             'Двойной щелчок по заголовку — развернуть / вернуть. «Закрыть» шлёт программе MV_EV_CLOSE, решает она.']
    for i, t in enumerate(notes):
        d.text((10, y + i * 20), t, font=ui, fill=(40, 40, 40))
    canvas = canvas.crop((0, 0, CW, y + len(notes) * 20 + 10))
    canvas.save(os.path.join(HERE, 'o4-frame.png'))


if __name__ == '__main__':
    main()
