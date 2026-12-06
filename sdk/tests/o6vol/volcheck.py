#!/usr/bin/env python3
"""О6.2 o6vol: the desktop's volumes (Диск; SD2 with a card, sketch o4-desk.png B) against the same drawn here
(../o4desk/deskcheck.py: the background, the icons, their names), columns 680..799, rows 30..199.

  volcheck.py <frames dir> <run output> <desk.h> <fonts dir>

The run prints "VOLSHOT name sd2" before each frame name_000.png."""
import os
import sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4font', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import deskcheck as DK  # noqa: E402
from mvfdraw import font  # noqa: E402

W, H = 800, 600
X0, Y0, Y1 = 680, 30, 200


def main():
    fdir_frames, run, dh, fdir = sys.argv[1:5]
    D, IC = DK.desk_h(dh)
    r12 = font(fdir, 'LiberationSans', 'Regular', 12)
    shots = [ln.split()[1:] for ln in open(run, encoding='utf-8', errors='replace').read().split('\n') if ln.startswith('VOLSHOT ')]
    if len(shots) < 4:
        print('volcheck: %d VOLSHOT lines' % len(shots))
        sys.exit(1)
    bad = cards = 0
    for name, sd2 in shots:
        ref = np.zeros((H, W, 3), np.int32)
        DK.gradv(ref, 0, 24, W, H - 24, D['TOP'], D['BOT'])
        DK.volumes(ref, D, IC, r12, sd2 == '1')
        cards += sd2 == '1'
        png = os.path.join(fdir_frames, name + '_000.png')
        if not os.path.exists(png):
            print('volcheck: no frame', png)
            bad += 1
            continue
        im = np.asarray(Image.open(png).convert('RGB')).astype(np.int32)[:H, :W]
        got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
        diff = np.any(got[Y0:Y1, X0:] != ref[Y0:Y1, X0:], axis=2)
        if diff.any():
            ys, xs = np.nonzero(diff)
            print('volcheck: %s: %d pixels differ, first at (%d, %d)' % (name, int(diff.sum()), xs[0] + X0, ys[0] + Y0))
            Image.fromarray((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(fdir_frames, name + '_ref.png'))
            bad += 1
    if bad:
        sys.exit(1)
    print('volcheck: %d frames of the desktop\'s volumes (%d with SD2\'s icon, %d without) the same as drawn here, pixel by pixel'
          % (len(shots), cards, len(shots) - cards))


if __name__ == '__main__':
    main()
