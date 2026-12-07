#!/usr/bin/env python3
"""О4.7 o4tab: the Alt+Tab frame the machine drew against the same drawn here: the desktop, the bar and the
windows as ../o4desk/deskcheck.py and ../o4deco/decocheck.py draw them; the switcher on layer 0 (FILL,
BLEND of the 48 x 48 icon, GLYPH) with its hardware shadow (../o4menu/menucheck.py); the layout OS-API 51's.

  tabcheck.py <frames dir> <run output> <desk.h> <frame.h> <fonts dir> <dir of the .mvx files>

"TABSHOT name lit-index name-hex ..." (the names by the last focus) before the frame name_000.png; the DESK*,
DECOWIN lines before it are its (WINS2: the windows anew). A program's own icon (correction 52): "TABICON name-hex
file.mvx", "DESKICONS file.mvx|- ..." (the Dock's), read from the .mvx as the machine got it."""
import os
import sys
import struct
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4font', 'o4deco', 'o4desk', 'o4menu'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
from mvfdraw import font, text, fill  # noqa: E402
import decocheck as DC  # noqa: E402
import deskcheck as DK  # noqa: E402
import menucheck as MC  # noqa: E402

W, H = 800, 600


def mvx_icon(path):
    """the 48 x 48 and the 40 x 40 of an MVX2 file's icon (big-endian ARGB4444 words)"""
    f = open(path, 'rb').read()
    at = struct.unpack_from('>I', f, 56)[0]
    assert at, path + ': no icon'
    w = np.frombuffer(f[at:at + 7808], '>u2').astype(np.int32)
    return w[:2304].reshape(48, 48), w[2304:].reshape(40, 40)


def main():
    fdir_frames, run, dh, fh, fdir, mdir = sys.argv[1:7]
    D, IC = DK.desk_h(dh)
    FD, ficons = DC.frame_h(fh)
    r13, b13 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Bold', 13)
    b12, r12 = font(fdir, 'LiberationSans', 'Bold', 12), font(fdir, 'LiberationSans', 'Regular', 12)
    val, wins, shots, own = {}, [], [], {}
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p and p[0] in ('DESKCLOCK', 'DESKBAR', 'DESKDOCK'):
            val[p[0]] = p[1:]
        elif p and p[0] == 'DESKICONS':
            val[p[0]] = [None if f == '-' else DK.half48(mvx_icon(os.path.join(mdir, f))[0]) for f in p[1:]]
        elif p and p[0] == 'TABICON':
            own[bytes.fromhex(p[1])] = mvx_icon(os.path.join(mdir, p[2]))[0]
        elif p and p[0] == 'WINS2':
            wins = []
        elif p and p[0] == 'DECOWIN':
            wins.append(p)
        elif p and p[0] == 'TABSHOT':
            shots.append((p[1:], dict(val), list(wins)))
    if len(shots) < 2 or any(len([k for k in v if k.startswith('DESK') and k != 'DESKICONS']) != 3 or not w for _, v, w in shots):
        print('tabcheck: no 2 TABSHOT lines, each after DESK* / DECOWIN lines')
        sys.exit(1)
    bad = 0
    for sh, val, wins in shots:
        name, sel, names = sh[0], int(sh[1]), [bytes.fromhex(x) for x in sh[2:]]
        n = len(names)
        ref = np.zeros((H, W, 3), np.int32)
        DK.desk(ref, D, IC, (r13, b13, b12, r12), val)
        for p in wins:
            DC.window(ref, FD, ficons, b13, p)
        m = min(n, 7)
        first = 0 if sel < 7 else sel - 6
        more = n > 7                 # О6.4 (o6-long.png B): triangles at the sides, "N из M" below (the test images: ru)
        pad = 18 if more else 0
        w, h = 100 * m + 20 + 2 * pad, 124 if more else 110
        x0, y0 = (W - w) // 2, (H - h) // 2
        MC.shadow(ref, x0, y0, w, h)
        fill(ref, x0, y0, w, h, D['SW_BG'])
        for rx, ry, rw, rh in ((1, 0, w - 2, 1), (1, h - 1, w - 2, 1), (0, 1, 1, h - 2), (w - 1, 1, 1, h - 2)):
            fill(ref, x0 + rx, y0 + ry, rw, rh, D['SW_LINE'])
        clip = (x0, y0, w, h)
        for k in range(m):
            x = x0 + 10 + pad + k * 100
            on = first + k == sel
            if on:
                fill(ref, x + 4, y0 + 8, 92, 94, D['SW_SEL'])
            DK.blend(ref, own.get(names[first + k], IC['win48']), x + 26, y0 + 16)
            f, col, raw = (b13 if on else r13), D['SW_TEXT' if on else 'SW_DIM'], names[first + k]
            cx, tw = x + 50, MC.width(f, raw)
            if tw > 92:              # whole UTF-8 characters cut, then "…"
                ell = '…'.encode()
                ew = MC.width(f, ell)
                while raw and tw + ew > 92:
                    k = len(raw) - 1
                    while k > 0 and (raw[k] & 0xC0) == 0x80:
                        k -= 1
                    raw = raw[:k]
                    tw = MC.width(f, raw)
                left = cx - (tw + ew) // 2
                text(ref, f, left, y0 + 86, raw, col, clip)
                text(ref, f, left + tw, y0 + 86, ell, col, clip)
            else:
                text(ref, f, cx - tw // 2, y0 + 86, raw, col, clip)
        if more:
            for side in (0, 1):
                lit = first + m < n if side else first > 0
                cx = x0 + (w - 14 if side else 14)
                for j in range(6):
                    fill(ref, cx + 3 - j if side else cx - 3 + j, y0 + 55 - j, 1, 2 * j + 1, D['SW_TEXT' if lit else 'SW_OFF'])
            lab = ('%d из %d' % (sel + 1, n)).encode()
            text(ref, r12, x0 + w - 10 - MC.width(r12, lab), y0 + h - 8, lab, D['SW_DIM'], clip)
        bad += MC.compare(fdir_frames, name, ref)
    if bad:
        sys.exit(1)
    print('tabcheck: the switcher\'s frame the same as drawn here by the blitter\'s and the compositor\'s formulas '
          'from desk.h, frame.h and the font files, pixel by pixel')


if __name__ == '__main__':
    main()
