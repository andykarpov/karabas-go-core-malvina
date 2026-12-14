#!/usr/bin/env python3
"""Н3.0 n30full: the frames. full_000.png: the whole screen is the full screen window's content (its colour, the red
15 x 15 at 0, 0, the blue 10 x 10 at 790, 590) - no top bar, no Dock, no frame; hint_000.png: the same with the
hint at the top middle (wm's HINT_BG box, white text) and nothing else changed.
    fullcheck.py <full png> <hint png> <test output> <os/wm/menu.h>"""
import re
import sys
import numpy as np
from PIL import Image


def q(c):                                   # RGB565 as the frame's 5 / 6 / 5 bits
    return np.array([c >> 16 & 255, c >> 8 & 255, c & 255]) >> np.array([3, 2, 3])


def frame(path):
    im = np.asarray(Image.open(path).convert('RGB')).astype(np.int32)
    return np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])


def main():
    full, hint, out, menu = sys.argv[1:5]
    col = int(re.search(r'^FULLWIN ([0-9A-F]{8})$', open(out).read(), re.M).group(1), 16)
    bg = int(re.search(r'#define HINT_BG 0x([0-9A-Fa-f]{8})u', open(menu).read()).group(1), 16)
    ref = np.zeros((600, 800, 3), np.int32)
    ref[:, :] = q(col)
    ref[0:15, 0:15] = q(0xC03020)
    ref[590:600, 790:800] = q(0x2060C0)
    got = frame(full)
    bad = np.argwhere((got != ref).any(axis=2))
    ok = True
    if len(bad):
        y, x = bad[0]
        print(f'fullcheck: full frame: {len(bad)} pixels differ, the first at {x}, {y}: {got[y, x]} not {ref[y, x]}')
        ok = False
    else:
        print('fullcheck: the full frame = the window\'s content, pixel by pixel (no top bar, no Dock, no frame)')
    h = frame(hint)
    diff = (h != ref).any(axis=2)
    ys, xs = np.nonzero(diff)
    if not len(ys):
        print('fullcheck: hint frame: no hint')
        return 1
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    box = h[y0:y1, x0:x1]
    white = (box == q(0xFFFFFF)).all(axis=2).sum()
    bgn = (box == q(bg)).all(axis=2).sum()
    if not (y0 == 10 and y1 == 38 and abs((x0 + x1) - 800) <= 1 and bgn > box.shape[0] * box.shape[1] // 2 and white > 50):
        print(f'fullcheck: hint frame: changed {x0}..{x1} x {y0}..{y1}, background {bgn}, white {white}: not the hint')
        ok = False
    else:
        print(f'fullcheck: the hint {x1 - x0} x 28 at the top middle (y 10), the rest the window\'s content')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
