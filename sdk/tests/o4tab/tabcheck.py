#!/usr/bin/env python3
"""О4.7 o4tab: the Alt+Tab frame the machine drew against the same drawn here: the desktop, the bar and the
windows as ../o4desk/deskcheck.py and ../o4deco/decocheck.py draw them; the switcher on layer 0 (FILL,
BLEND of the 48 x 48 icon, GLYPH) with its hardware shadow (../o4menu/menucheck.py); the layout OS-API 51's.

  tabcheck.py <frames dir> <run output> <desk.h> <frame.h> <fonts dir>

"TABSHOT name programs lit-index name-hex" before the frame name_000.png."""
import os
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4font', 'o4deco', 'o4desk', 'o4menu'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
from mvfdraw import font, text, fill  # noqa: E402
import decocheck as DC  # noqa: E402
import deskcheck as DK  # noqa: E402
import menucheck as MC  # noqa: E402

W, H = 800, 600


def main():
    fdir_frames, run, dh, fh, fdir = sys.argv[1:6]
    D, IC = DK.desk_h(dh)
    FD, ficons = DC.frame_h(fh)
    r13, b13 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Bold', 13)
    b12, r12 = font(fdir, 'LiberationSans', 'Bold', 12), font(fdir, 'LiberationSans', 'Regular', 12)
    val, wins, shots = {}, [], []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p and p[0] in ('DESKCLOCK', 'DESKBAR', 'DESKDOCK'):
            val[p[0]] = p[1:]
        elif p and p[0] == 'DECOWIN':
            wins.append(p)
        elif p and p[0] == 'TABSHOT':
            shots.append(p[1:])
    if len(val) != 3 or not wins or not shots:
        print('tabcheck: no DESK* / DECOWIN / TABSHOT lines')
        sys.exit(1)
    bad = 0
    for name, n, sel, nh in shots:
        n, sel = int(n), int(sel)
        ref = np.zeros((H, W, 3), np.int32)
        DK.desk(ref, D, IC, (r13, b13, b12, r12), val)
        for p in wins:
            DC.window(ref, FD, ficons, b13, p)
        m = min(n, 7)
        first = 0 if sel < 7 else sel - 6
        w, h = 100 * m + 20, 110
        x0, y0 = (W - w) // 2, 380
        MC.shadow(ref, x0, y0, w, h)
        fill(ref, x0, y0, w, h, D['SW_BG'])
        for rx, ry, rw, rh in ((1, 0, w - 2, 1), (1, h - 1, w - 2, 1), (0, 1, 1, h - 2), (w - 1, 1, 1, h - 2)):
            fill(ref, x0 + rx, y0 + ry, rw, rh, D['SW_LINE'])
        for k in range(m):
            x = x0 + 24 + k * 100
            if first + k == sel:
                fill(ref, x - 10, y0 + 12, 68, 64, D['SW_SEL'])
            DK.blend(ref, IC['win48'], x, y0 + 18)
        raw = bytes.fromhex(nh)
        text(ref, b13, x0 + (w - MC.width(b13, raw)) // 2, y0 + 96, raw, D['SW_TEXT'], (x0, y0, w, h))
        bad += MC.compare(fdir_frames, name, ref)
    if bad:
        sys.exit(1)
    print('tabcheck: the switcher\'s frame the same as drawn here by the blitter\'s and the compositor\'s formulas '
          'from desk.h, frame.h and the font files, pixel by pixel')


if __name__ == '__main__':
    main()
