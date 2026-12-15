#!/usr/bin/env python3
"""О10.3 o10ui: the frames of BASIC's windows against the references (--update: written, after a look).

  check.py <run output> <shots dir> <ref dir> [--update]

UISHOT <name> x y w h: <shots>/<name>_000.png cropped to it = <ref>/<name>.png."""
import os
import sys
from PIL import Image

N = 12


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad, n = 0, 0
    for line in open(run, errors='replace'):
        if not line.startswith('UISHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('o10uicheck: frame %s: not as %s' % (name, r))
            bad += 1
    if n != N:
        print('o10uicheck: %d frames, not %d' % (n, N))
        bad += 1
    if not bad:
        print('o10uicheck: %d frames %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
