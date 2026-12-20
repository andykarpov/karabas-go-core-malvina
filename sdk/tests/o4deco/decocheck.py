#!/usr/bin/env python3
"""О4.7 o4deco: the frame the machine drew against the windows drawn here from the approved style (frame.h:
its colours and button masks, read by this script) and the committed fonts (tests/o4font/mvfdraw.py).

  decocheck.py <frame.png> <run output> <frame.h> <fonts dir>

"DECODESK argb", then "DECOWIN x y w h decorated focused hot argb title-hex" bottom first (the outer
rectangle; hot: the lit button, 1 minimise .. 3 close, 0 none). A decorated window: a 1-pixel border, the
title bar DECO_TB high, its shadow (О15.2), the buttons at its right (a lit one on its colour, the close glyph white then), the
title (63 bytes kept, whole characters) in Malvina Sans Bold 13 at (10, 18) cut as mv_text_fit to the buttons less 18; the content: the
client's colour, 15 x 15 red at its top left, 10 x 10 blue at its bottom right (clipped fills).
"DECOGLIDE n": in the next n + 3 latches no window layer above y 0 (VBL moves a window dragged by its title)."""
import os
import re
import sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'o4font'))
from mvfdraw import font, text, fit, fill, mask  # noqa: E402


def frame_h(path):
    s = open(path).read()
    d = {m.group(1): int(m.group(2), 0) for m in re.finditer(r'#define DECO_(\w+) (0x[0-9A-Fa-f]+|\d+)u?', s)}
    body = s[s.index('deco_icon'):]
    vals = [int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]{2})\b', body)]
    assert len(vals) == 3 * 128
    icons = []
    for k in range(3):
        b = np.array(vals[k * 128:(k + 1) * 128], np.int32).reshape(16, 8)
        a = np.zeros((16, 16), np.int32)
        a[:, 0::2] = b >> 4
        a[:, 1::2] = b & 15
        icons.append(a)
    return d, icons


def cut63(raw):
    """the server keeps 63 bytes of a title, whole UTF-8 characters"""
    raw = raw[:63]
    k = len(raw)
    while k and raw[k - 1] & 0xC0 == 0x80:
        k -= 1
    if k and raw[k - 1] >= 0xC0:
        b = raw[k - 1]
        if len(raw) - (k - 1) < (2 if b < 0xE0 else 3 if b < 0xF0 else 4):
            raw = raw[:k - 1]
    return raw


def outline(ref, x, y, w, h, c):
    fill(ref, x, y, w, 1, c)
    fill(ref, x, y + h - 1, w, 1, c)
    fill(ref, x, y, 1, h, c)
    fill(ref, x + w - 1, y, 1, h, c)


def content(ref, x, y, w, h, c):
    fill(ref, x, y, w, h, c)
    fill(ref, x, y, min(15, w), min(15, h), 0xFFC03020)
    fill(ref, x + w - 10, y + h - 10, 10, 10, 0xFF2060C0)


SH_T = [256, 230, 198, 164, 130, 98, 70, 45, 25, 10]     # docs/HW.md (as tests/o4menu/menucheck.py)


def shadow(ref, x, y, w, h, base=None):
    """О15.2: every decorated window has the hardware shadow on what is under it (docs/HW.md); base: what is under
    it without the shadows of the layers below (one shadow per layer, no summing: a layer's shadow over another
    layer's shadow darkens the unshadowed pixel)"""
    x0, x1, y0, y1 = x + 8, x + 4 + w - 1 - 4, y + 10, y + 6 + h - 1 - 4
    for py in range(max(0, y + 1), min(600, y + h + 11)):
        for px in range(max(0, x - 1), min(800, x + w + 9)):
            if x <= px < x + w and y <= py < y + h:
                continue
            dx = x0 - px if px < x0 else px - x1 if px > x1 else 0
            dy = y0 - py if py < y0 else py - y1 if py > y1 else 0
            if dx >= 10 or dy >= 10:
                continue
            k = (((SH_T[dy] * 102) >> 8) * 256) >> 8
            st = (SH_T[dx] * k) >> 8
            r5, g6, b5 = (ref if base is None else base)[py, px]
            c8 = [(r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)]
            c8 = [c - ((c * st) >> 8) for c in c8]
            ref[py, px] = [c8[0] >> 3, c8[1] >> 2, c8[2] >> 3]


def window(ref, D, icons, bold, p, shade=True):
    """a "DECOWIN" line's window"""
    TB = D['TB']
    x, y, w, h, deco, foc, hot = map(int, p[1:8])
    col = int(p[8], 16)
    raw = cut63(bytes.fromhex(p[9]) if p[9] != '-' else b'')
    if not deco:
        content(ref, x, y, w, h, col)
        return
    g = lambda k: D[k] if foc else D[k + '_OFF']
    if shade:
        shadow(ref, x, y, w, h)
    outline(ref, x, y, w, h, g('BORDER'))
    fill(ref, x + 1, y + 1, w - 2, TB, g('BAR'))
    content(ref, x + 1, y + 1 + TB, w - 2, h - TB - 2, col)
    kinds = {'1': (2,), '2': (0, 2)}.get(p[10] if len(p) > 10 else '0', (0, 1, 2))   # a dialog: only "close"; 2 (О26): of one size, no maximise
    bx = w - 1 - len(kinds) * TB
    clip = (max(x, 0), max(y, 0), min(x + w, 800) - max(x, 0), min(y + h, 600) - max(y, 0))
    for at, k in enumerate(kinds):
        lit = hot == k + 1
        cx = bx + at * TB
        if lit:
            fill(ref, x + cx, y + 1, TB, TB, D['CLOSE_HOVER'] if k == 2 else D['HOVER'])
        mask(ref, icons[k], x + cx + 4, y + 5, 0xFFFFFFFF if lit and k == 2 else g('ICON'), clip)
    n = fit(bold, raw, bx - 18)
    text(ref, bold, x + 10, y + 18, raw[:n], g('TEXT'), clip)


def glide(lines, i, p):
    """"DECOGLIDE n [lo hi]": in the next n + 3 latches every window layer's y in lo .. hi (0 .. 4095); О27: but the Dock's
    own layer (y 564: a dragged window went over its place)"""
    want = int(p[1]) + 3
    lo, hi = (int(p[2]), int(p[3])) if len(p) > 3 else (0, 4095)
    got = [l.split() for l in lines[i + 1:] if l.startswith('GLIDE ')][:want]
    bad = 0
    if len(got) < want:
        print('decocheck: DECOGLIDE: %d latches of %d' % (len(got), want))
        bad += 1
    for f in got:
        for L in range(7):
            k = f.index('W%d' % L)
            if f[k + 1] == '1' and f[k + 3] != '564' and not lo <= int(f[k + 3]) <= hi:
                print('decocheck: latch %s: layer %d at y %s, not in %d .. %d (dragged by the title out of the field)' % (f[1], L, f[k + 3], lo, hi))
                bad += 1
    return bad


def main():
    shot, run, fh, fdir = sys.argv[1:5]
    D, icons = frame_h(fh)
    bold = font(fdir, 'MalvinaSans', 'Bold', 13)
    ref = np.zeros((600, 800, 3), np.int32)
    lines = open(run, encoding='utf-8', errors='replace').read().split('\n')
    nwin = glides = bad = 0
    for i, ln in enumerate(lines):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'DECODESK':
            fill(ref, 0, 0, 800, 600, int(p[1], 16))
        elif p[0] == 'DECOWIN':
            nwin += 1
            window(ref, D, icons, bold, p)
        elif p[0] == 'DECOGLIDE':
            glides += 1
            bad += glide(lines, i, p)
    if not nwin or not glides:
        print('decocheck: no DECOWIN / DECOGLIDE lines')
        sys.exit(1)
    if not os.path.exists(shot):
        print('decocheck: no frame', shot)
        sys.exit(1)
    im = np.asarray(Image.open(shot).convert('RGB')).astype(np.int32)[:600, :800]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
    diff = np.any(got != ref, axis=2)
    nd = int(diff.sum())
    if nd:
        ys, xs = np.nonzero(diff)
        print('decocheck: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d, columns %d..%d'
              % (nd, xs[0], ys[0], tuple(got[ys[0], xs[0]]), tuple(ref[ys[0], xs[0]]), ys.min(), ys.max(), xs.min(), xs.max()))
        Image.fromarray(((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8)))).save(os.path.join(os.path.dirname(shot), 'deco_ref.png'))
    if nd or bad:
        sys.exit(1)
    print('decocheck: %d windows, the frame the same as drawn here from frame.h and the font files, pixel by pixel; '
          'dragged by the title, no layer above the screen' % nwin)


if __name__ == '__main__':
    main()
