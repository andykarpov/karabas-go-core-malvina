#!/usr/bin/env python3
"""О9.4 o9mc: the screens of Malvina Commander (MCSHOT) against ref/<name>.png (--update: written, after a look).
   mccheck.py <run output> <shots dir> <ref dir> <frames wanted> [--update]"""
import os
import sys
from PIL import Image

WIN = (40, 46, 708, 482)    # the terminal's window: the clock of the top bar is the host's time


def main():
    run, shots, ref, want = sys.argv[1:5]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('MCSHOT '):
            continue
        name = line.split()[1]
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop(WIN)
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('mccheck: frame %s: not as %s' % (name, r))
            bad += 1
    if n != int(want):
        print('mccheck: %d frames, want %s' % (n, want))
        bad += 1
    if not bad:
        print('mccheck: %d frames %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
