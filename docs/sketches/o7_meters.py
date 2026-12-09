#!/usr/bin/env python3
"""О7.5 sketch o7-meters.png: the player's level meters with the off segments dimmed, as LED meters (user's wish
2026-12-09: «вместо черных прямоугольников — затемнённые индикаторы»). Rows: now (black), А (off at 20 %), Б (off at
35 %); each: MOD 4 channels and MIDI 16, at 2x."""
import os
import sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o7_media as M  # noqa: E402

BG = (40, 44, 52)
GREEN, YELLOW, RED = (90, 200, 110), (240, 200, 70), (230, 90, 70)


def mix(c, k):
    return tuple(int(BG[i] + (c[i] - BG[i]) * k) for i in range(3))


def meters(b, x, y, levels, w, h, gap, labels, dim):
    for k, v in enumerate(levels):
        xx = x + k * (w + gap)
        M.TK.rect(b, xx, y, w, h, BG)
        f = int(h * v)
        for j in range(h):
            if j % 3 == 2:
                continue
            c = GREEN if j < h * 0.7 else YELLOW if j < h * 0.88 else RED
            if j >= f:
                if not dim:
                    continue
                c = mix(c, dim)
            M.TK.rect(b, xx + 1, y + h - 1 - j, w - 2, 1, c)
        t = labels[k]
        M.FR.text(b, M.R, 11, xx + (w - M.FR.width(M.R, 11, t)) // 2, y + h + 13, t, M.DIM)


def cell(dim):
    b = np.zeros((150, 840, 3), dtype=np.int32) + 255
    meters(b, 10, 10, [0.8, 0.45, 0.92, 0.3], 86, 46, 8, ['1', '2', '3', '4'], dim)
    lv = [0.7, 0.5, 0.0, 0.85, 0.3, 0.0, 0.6, 0.0, 0.0, 0.95, 0.4, 0.0, 0.2, 0.0, 0.0, 0.0]
    meters(b, 410, 10, lv, 18, 46, 6, [str(k + 1) for k in range(16)], dim)
    im = Image.fromarray(b[:80, :, :].clip(0, 255).astype('uint8'))
    return im.resize((im.width * 2, im.height * 2), Image.NEAREST)


def main():
    rows = [('сейчас: погашенные — чёрные', None), ('А: погашенные сегменты — 20 % яркости', 0.2), ('Б: погашенные сегменты — 35 % яркости', 0.35)]
    cells = [cell(d) for _, d in rows]
    W, H = cells[0].width, cells[0].height
    out = np.zeros((len(rows) * (H + 40) + 10, W + 20, 3), dtype=np.int32) + 236
    for i, (t, _) in enumerate(rows):
        y = 10 + i * (H + 40)
        M.FR.text(out, M.B, 15, 10, y + 18, t, (30, 34, 40))
        out[y + 28:y + 28 + H, 10:10 + W] = np.asarray(cells[i]).astype(np.int32)
    Image.fromarray(out.clip(0, 255).astype('uint8')).save(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'o7-meters.png'))


if __name__ == '__main__':
    main()
