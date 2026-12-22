#!/usr/bin/env python3
"""О39 o39bar: the frames of the top bar's keymap and clock (BARSHOT): x 370 .. 800, y 0 .. 320 (s1: the whole screen)
against ref/<name>.png (--update: written, after a look).   barcheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image

WANT = ['k1', 'k2', 'c1', 'c2', 'c3', 's1']


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = 0
    names = [line.split()[1] for line in open(run, errors='replace') if line.startswith('BARSHOT ')]
    for name in names:
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB')
        if name != 's1':
            im = im.crop((370, 0, 800, 320))
        r = os.path.join(ref, name + '.png')
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('barcheck: frame %s: not as %s' % (name, r))
            bad += 1
    if names != WANT:
        print('barcheck: frames %s, want %s' % (names, WANT))
        bad += 1
    if not bad:
        print('barcheck: %d frames %s' % (len(names), 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
