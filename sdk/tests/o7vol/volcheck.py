#!/usr/bin/env python3
"""О7.4 o7vol: the frames of the volume in the top bar (VOLSHOT): x 470 .. 800, y 0 .. 250 of the screen against
ref/<name>.png (--update: written, after a look).   volcheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('VOLSHOT '):
            continue
        name = line.split()[1]
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((470, 0, 800, 250))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('volcheck: frame %s: not as %s' % (name, r))
            bad += 1
    if n != 6:
        print('volcheck: %d frames, want 6' % n)
        bad += 1
    if not bad:
        print('volcheck: %d frames %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
