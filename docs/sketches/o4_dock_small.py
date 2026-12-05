#!/usr/bin/env python3
"""О4.8 sketch for approval: a lower Dock (the user on the board, 2026-12-05: "раза в 2 меньше").
Over a real frame of the demo (o4demo in the emulator): its Dock rows drawn again from the desktop's
gradient, then the Dock as wm draws it (the base mixed at DESK_DOCK_A, the top line, a dot under each
running program), in three heights:
    now  56 px, icons 40 (pitch 48)
    A    32 px, icons 24 (pitch 32): the programs' 48 x 48 halved (2 x 2 average, as wm would do once)
    B    40 px, icons 32 (pitch 40): a third icon size, 32 x 32, in MVX2 (or scaled by wm 1.5 times)
Each: the bottom 150 rows 1:1 and the Dock twice as large.

    python3 docs/sketches/o4_dock_small.py <demo frame.png>  ->  docs/sketches/o4-dock-small.png
"""
import os
import sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_desk as DK    # noqa: E402
import o4_frame as FR   # noqa: E402

ROOT = os.path.join(HERE, '..', '..')
DOCK, LINE, DOT, ALPHA = (0x0A, 0x0E, 0x14), (0x5A, 0x68, 0x7C), (0xC8, 0xDC, 0xFF), 146
W, H = 800, 600


def halve(im):                          # 48 -> 24: the 2 x 2 average (premultiplied)
    a = np.asarray(im.convert('RGBA')).astype(np.int32)
    rgb, al = a[..., :3] * a[..., 3:4], a[..., 3:4]
    s = lambda x: x[0::2, 0::2] + x[1::2, 0::2] + x[0::2, 1::2] + x[1::2, 1::2]
    al2 = s(al)
    out = np.zeros((24, 24, 4), np.uint8)
    out[..., :3] = np.where(al2 > 0, s(rgb) // np.maximum(al2, 1), 0)
    out[..., 3:4] = al2 // 4
    return Image.fromarray(out, 'RGBA')


def to4444(im):                         # what ARGB4444 keeps
    a = (np.asarray(im.convert('RGBA')).astype(np.int32) >> 4) * 17
    return Image.fromarray(a.astype(np.uint8), 'RGBA')


def put(buf, im, x, y):
    a = np.asarray(im).astype(np.int32)
    h, w = a.shape[:2]
    al = a[..., 3:4]
    buf[y:y + h, x:x + w] = (buf[y:y + h, x:x + w] * (255 - al) + a[..., :3] * al) // 255


def mix(buf, x, y, w, h, c):
    buf[y:y + h, x:x + w] = (buf[y:y + h, x:x + w] * (256 - ALPHA) + np.array(c) * ALPHA) >> 8


def dock(buf, icons, dh, n, pitch, top):
    w = 12 + pitch * (len(icons) + 1) + 6 + 12
    x0, y = (W - w) // 2, H - dh - 4
    mix(buf, x0 + 1, y + 1, w - 2, dh - 2, DOCK)
    mix(buf, x0, y + 1, 1, dh - 2, DOCK)
    mix(buf, x0 + w - 1, y + 1, 1, dh - 2, DOCK)
    mix(buf, x0 + 1, y + dh - 1, w - 2, 1, DOCK)
    buf[y, x0 + 1:x0 + w - 1] = LINE
    x, off = x0 + 12, (pitch - n) // 2
    for im in icons:
        put(buf, im, x + off, y + top)
        buf[y + dh - 5:y + dh - 3, x + pitch // 2 - 2:x + pitch // 2 + 2] = DOT
        x += pitch
    buf[y + 6:y + dh - 6, x + 1] = LINE
    x += 6
    put(buf, to4444(DK.small(DK.icon('trash'), n)), x + off, y + top)
    return x0, y, w


def main():
    frame = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.int32)
    tile = frame[:, 0:4]
    bg = np.tile(tile, (1, W // 4, 1))
    win = to4444(DK.small(DK.icon('win'), 40))
    apps48 = [Image.open(os.path.join(ROOT, 'sdk', 'tests', 'o4tab', n + '.png')) for n in ('paint', 'clock')]
    rows = []
    for name, dh, n, pitch, top in (('сейчас: 56 px, значки 40', 56, 40, 48, 6),
                                     ('A: 32 px, значки 24', 32, 24, 32, 3),
                                     ('B: 40 px, значки 32', 40, 32, 40, 3)):
        buf = frame.copy()
        buf[H - 64:] = bg[H - 64:]
        if n == 40:
            icons = [win, to4444(apps48[0].resize((40, 40), Image.LANCZOS)), to4444(apps48[1].resize((40, 40), Image.LANCZOS)), win]
        elif n == 24:
            w24 = to4444(DK.small(DK.icon('win'), 24))
            icons = [w24, to4444(halve(apps48[0])), to4444(halve(apps48[1])), w24]
        else:
            w32 = to4444(DK.small(DK.icon('win'), 32))
            icons = [w32, to4444(apps48[0].resize((32, 32), Image.LANCZOS)), to4444(apps48[1].resize((32, 32), Image.LANCZOS)), w32]
        x0, y, w = dock(buf, icons, dh, n, pitch, top)
        strip = buf[H - 150:]
        zoom = np.repeat(np.repeat(buf[y - 6:H, x0 - 10:x0 + w + 10], 2, 0), 2, 1)
        head = np.full((26, W, 3), 0xF4, np.int32)
        FR.text(head, FR.BOLD, 14, 10, 18, name + (f'  (поле окон: {H - dh - 8 - 24} строк, сейчас 512)'), (30, 34, 40))
        z = np.full((zoom.shape[0] + 10, W, 3), 0xF4, np.int32)
        z[5:5 + zoom.shape[0], 10:10 + zoom.shape[1]] = zoom
        rows += [head, strip, z]
    out = np.concatenate(rows).clip(0, 255).astype(np.uint8)
    Image.fromarray(out).save(os.path.join(HERE, 'o4-dock-small.png'))


if __name__ == '__main__':
    main()
