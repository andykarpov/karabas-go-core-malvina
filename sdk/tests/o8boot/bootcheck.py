#!/usr/bin/env python3
"""О8.5 o8boot: the whole screens of the start (BOOTSHOT) against ref/<name>.png (--update: written, after a look).
   bootcheck.py <run output> <shots dir> <ref dir> <frames wanted> [--update]"""
import os
import sys
from PIL import Image


def main():
    run, shots, ref, want = sys.argv[1:5]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('BOOTSHOT '):
            continue
        name = line.split()[1]
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB')
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('bootcheck: frame %s: not as %s' % (name, r))
            bad += 1
    if n != int(want):
        print('bootcheck: %d frames, want %s' % (n, want))
        bad += 1
    if not bad:
        print('bootcheck: %d frames %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
