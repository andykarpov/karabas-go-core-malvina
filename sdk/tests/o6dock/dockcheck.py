#!/usr/bin/env python3
"""О6.1 o6dock: the Dock with pinned programs and a program's menu above it (OS-API 61) against the same drawn
here: ../o4desk/deskcheck.py's Dock (the programs' 24 x 24: their files' 48 x 48 halved; a dot only on a running
one), ../o6menu/menucheck6.py's menu at the item's left, its bottom at 560. Rows 376 .. 599 compared (the test's
windows lie above them).

  dockcheck.py <frames dir> <run output> <desk.h> <menu.h> <fonts dir> <programs dir>

The run prints DESKCLOCK / DESKBAR, the menu's MENUITEM lines (as o6menu's, no icon), then
"DOCKSHOT name file,file.. dot,dot.. item|-" before each frame name_000.png."""
import os
import sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o6menu', 'o4menu', 'o4font', 'o4deco', 'o4desk', 'o4tab'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import menucheck6 as M6  # noqa: E402
import menucheck as MC  # noqa: E402
import deskcheck as DK  # noqa: E402
from tabcheck import mvx_icon  # noqa: E402
from mvfdraw import font  # noqa: E402

W, H, Y0 = 800, 600, 376


def main():
    fdir_frames, run, dh, mh, fdir, pdir = sys.argv[1:7]
    D, IC = DK.desk_h(dh)
    M, marks = MC.menu_h(mh)
    r13, b13 = font(fdir, 'MalvinaSans', 'Regular', 13), font(fdir, 'MalvinaSans', 'Bold', 13)
    b12, r12 = font(fdir, 'MalvinaSans', 'Bold', 12), font(fdir, 'MalvinaSans', 'Regular', 12)
    val, items, shots = {}, [], []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] in ('DESKCLOCK', 'DESKBAR'):
            val[p[0]] = p[1:]
        elif p[0] == 'MENUITEM':
            items.append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), b'' if p[6] == '-' else bytes.fromhex(p[6])))
        elif p[0] == 'DOCKSHOT':
            shots.append(p[1:])
    if len(val) != 2 or len(items) != 8 or len(shots) < 3:
        print('dockcheck: no DESK* / 8 MENUITEM / 3 DOCKSHOT lines')
        sys.exit(1)
    bad = 0
    for name, files, dots, it in shots:
        files = files.split(',')
        v = dict(val)
        v['DESKDOCK'] = [str(len(files))]
        v['DESKICONS'] = [DK.half48(mvx_icon(os.path.join(pdir, f))[0]) for f in files]
        v['DESKDOTS'] = [d == '1' for d in dots.split(',')]
        ref = np.zeros((H, W, 3), np.int32)
        DK.desk(ref, D, IC, (r13, b13, b12, r12), v)
        if it != '-':
            mn = M6.Menu6(items, [0] * len(items), M, marks, r13, b13)
            rows = mn.rows(0, -1)
            mw, mhh = mn.size(rows, -1)
            x = (W - (8 + 32 * (len(files) + 1) + 8 + 8)) // 2 + 8 + 32 * int(it)
            y = 560 - mhh
            MC.shadow(ref, x, y, mw, mhh)
            mn.draw6(ref, x, y, mw, mhh, rows, -1, 0, False)
        png = os.path.join(fdir_frames, name + '_000.png')
        if not os.path.exists(png):
            print('dockcheck: no frame', png)
            bad += 1
            continue
        im = np.asarray(Image.open(png).convert('RGB')).astype(np.int32)[:H, :W]
        got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
        diff = np.any(got[Y0:] != ref[Y0:], axis=2)
        if diff.any():
            ys, xs = np.nonzero(diff)
            print('dockcheck: %s: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d, columns %d..%d'
                  % (name, int(diff.sum()), xs[0], ys[0] + Y0, tuple(got[ys[0] + Y0, xs[0]]), tuple(ref[ys[0] + Y0, xs[0]]),
                     ys.min() + Y0, ys.max() + Y0, xs.min(), xs.max()))
            Image.fromarray((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(fdir_frames, name + '_ref.png'))
            bad += 1
    if bad:
        sys.exit(1)
    print('dockcheck: %d frames (2 pins not running, one started: its dot, a pin\'s menu above the Dock) the same as drawn here '
          'by the blitter\'s and the compositor\'s formulas, rows %d .. %d, pixel by pixel' % (len(shots), Y0, H - 1))


if __name__ == '__main__':
    main()
