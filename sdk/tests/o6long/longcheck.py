#!/usr/bin/env python3
"""О6.4 o6long: the Dock with more programs than its 24 cells (o6-long.png B: icons 16 a step 24) against the same
drawn here by ../o4desk/deskcheck.py (the programs' 16 x 16: their files' 48 x 48 by 3 x 3); rows 470 .. 599.

  longcheck.py <frames dir> <run output> <desk.h> <fonts dir> <Clock.mvx>

The run prints DESKCLOCK / DESKBAR and "LONGDOCK name programs pinned" before the frame name_000.png (all the
programs copies of Clock; the pinned ones first, not running)."""
import os
import sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4menu', 'o4font', 'o4deco', 'o4desk', 'o4tab'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import deskcheck as DK  # noqa: E402
from tabcheck import mvx_icon  # noqa: E402
from mvfdraw import font  # noqa: E402

W, H, Y0 = 800, 600, 470


def main():
    fdir_frames, run, dh, fdir, clock = sys.argv[1:6]
    D, IC = DK.desk_h(dh)
    r13, b13 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Bold', 13)
    b12, r12 = font(fdir, 'LiberationSans', 'Bold', 12), font(fdir, 'LiberationSans', 'Regular', 12)
    val, shots = {}, []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p and p[0] in ('DESKCLOCK', 'DESKBAR'):
            val[p[0]] = p[1:]
        elif p and p[0] == 'LONGDOCK':
            shots.append((p[1], int(p[2]), int(p[3])))
    if len(val) != 2 or not shots:
        print('longcheck: no DESK* / LONGDOCK lines')
        sys.exit(1)
    small = DK.third48(mvx_icon(clock)[0])
    bad = 0
    for name, n, pinned in shots:
        v = dict(val)
        v['DESKDOCK'] = [str(n)]
        v['DESKICONS16'] = [small] * n
        v['DESKDOTS'] = [k >= pinned for k in range(n)]
        ref = np.zeros((H, W, 3), np.int32)
        DK.desk(ref, D, IC, (r13, b13, b12, r12), v)
        png = os.path.join(fdir_frames, name + '_000.png')
        if not os.path.exists(png):
            print('longcheck: no frame', png)
            bad += 1
            continue
        im = np.asarray(Image.open(png).convert('RGB')).astype(np.int32)[:H, :W]
        got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
        diff = np.any(got[Y0:] != ref[Y0:], axis=2)
        if diff.any():
            ys, xs = np.nonzero(diff)
            print('longcheck: %s: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d, columns %d..%d'
                  % (name, int(diff.sum()), xs[0], ys[0] + Y0, tuple(got[ys[0] + Y0, xs[0]]), tuple(ref[ys[0] + Y0, xs[0]]),
                     ys.min() + Y0, ys.max() + Y0, xs.min(), xs.max()))
            Image.fromarray((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(fdir_frames, name + '_ref.png'))
            bad += 1
    if bad:
        sys.exit(1)
    print('longcheck: the Dock of %d programs (icons 16, a step 24) the same as drawn here, pixel by pixel' % shots[0][1])


if __name__ == '__main__':
    main()
