#!/usr/bin/env python3
"""О5.3 o5term: the terminal's content in the frame, pixel by pixel, against the session of the approved sketch
(docs/sketches/o5_term.py: SESSION, theme A) drawn as apps/term/term.c draws a row: backgrounds, then the text
by runs of one colour and weight (tests/o4font/mvfdraw.py, the blitter's A4 masks), the cursor a block, the
scroll bar.
    termcheck.py <shot.png> <fonts dir> <sketches dir> <out dir>"""
import os
import sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'o4font'))
import mvfdraw as M  # noqa: E402

CW, CH, PAD, SB, BASE = 8, 16, 4, 16, 12
COLS, ROWS = 80, 25
WPX, HPX = 2 * PAD + COLS * CW + SB, 2 * PAD + ROWS * CH
X0, Y0 = 40 + 1, 46 + 1 + 24            # the window's outer corner (term.c), its border and title bar (frame.h)


def argb(c):
    return 0xFF000000 | c[0] << 16 | c[1] << 8 | c[2]


def cells(S):
    """the grid sessprog.c prints: (ch, fg, bg, bold) with fg / bg a palette index or None"""
    g = [[(' ', None, None, False) for _ in range(COLS)] for _ in range(ROWS)]
    for r, segs in enumerate(S.SESSION):
        c = 0
        for t, col, bold in segs:
            for ch in t:
                g[r][c] = (ch, col, None, bold)
                c += 1
    for k in range(16):
        g[23][3 * k] = g[23][3 * k + 1] = (' ', None, k, False)
    for i, ch in enumerate('<- ANSI 0..15'):
        g[23][49 + i] = (ch, 8, None, False)
    cur = (len(S.SESSION) - 1, sum(len(t) for t, _, _ in S.SESSION[-1]))
    return g, cur


def render(fdir, S):
    T = S.THEMES['A']
    bg0, fg0 = argb(T['bg']), argb(T['fg'])
    pal = [argb(c) for c in T['pal']]
    reg = M.font(fdir, 'LiberationMono', 'Regular', 13)
    bold = M.font(fdir, 'LiberationMono', 'Bold', 13)
    ref = np.zeros((HPX, WPX, 3), np.int32)
    M.fill(ref, 0, 0, WPX - SB, HPX, bg0)
    g, cur = cells(S)
    for r in range(ROWS):
        row = np.zeros((CH, 800, 3), np.int32)
        M.fill(row, 0, 0, COLS * CW, CH, bg0)
        fg = [fg0 if c[1] is None else pal[c[1]] for c in g[r]]
        bg = [bg0 if c[2] is None else pal[c[2]] for c in g[r]]
        if r == cur[0]:
            fg[cur[1]], bg[cur[1]] = bg0, argb(T['cur'])
        i = 0
        while i < COLS:
            j = i
            while j < COLS and bg[j] == bg[i]:
                j += 1
            if bg[i] != bg0:
                M.fill(row, i * CW, 0, (j - i) * CW, CH, bg[i])
            i = j
        i = 0
        while i < COLS:
            j = i
            while j < COLS and fg[j] == fg[i] and g[r][j][3] == g[r][i][3]:
                j += 1
            t = ''.join(c[0] for c in g[r][i:j])
            if t.strip(' '):
                M.text(row, bold if g[r][i][3] else reg, i * CW, BASE, t.encode(), fg[i], (0, 0, 800, CH))
            i = j
        ref[PAD + r * CH:PAD + (r + 1) * CH, PAD:PAD + COLS * CW] = row[:, :COLS * CW]
    x = WPX - SB
    M.fill(ref, x, 0, SB, HPX, argb(T['sb']))
    for j in range(4):
        M.fill(ref, x + 4 + 4 - j, 6 + j, 2 * j + 1, 1, argb(T['arrow']))
        M.fill(ref, x + 4 + 4 - (3 - j), HPX - 10 + j, 2 * (3 - j) + 1, 1, argb(T['arrow']))
    y0, y1 = 18, HPX - 18
    th = min(max(16, (HPX - 32) * ROWS // ROWS), y1 - y0)
    M.fill(ref, x + 4, y1 - th, SB - 8, th, argb(T['thumb']))
    return ref


def main():
    shot, fdir, sdir, odir = sys.argv[1:5]
    sys.path.insert(0, sdir)
    import o5_term as S
    im = np.asarray(Image.open(shot).convert('RGB')).astype(np.int32)[:600, :800]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])[Y0:Y0 + HPX, X0:X0 + WPX]
    ref = render(fdir, S)
    bad = np.any(got != ref, axis=2)
    n = int(bad.sum())
    Image.fromarray((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(odir, 'term_ref.png'))
    if n:
        ys, xs = np.nonzero(bad)
        print('termcheck: %d pixels differ, the first at %d,%d (row %d, column %d)' % (n, xs[0], ys[0], (ys[0] - PAD) // CH, (xs[0] - PAD) // CW))
        sys.exit(1)
    print('termcheck: the content %dx%d = the sketch\'s session, pixel by pixel' % (WPX, HPX))


if __name__ == '__main__':
    main()
