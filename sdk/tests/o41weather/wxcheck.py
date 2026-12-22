#!/usr/bin/env python3
"""О41 o41weather: the frames (WXSHOT) - w1 the bar x 300 .. 800, y 0 .. 30; w2 the popover's place x 300 .. 800, y 0 .. 290;
s1 .. s3 the whole screen - against ref/<name>.png (--update: written, after a look).
   wxcheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image

WANT = ['w1', 'w2', 's1', 's2', 's3']
CROP = {'w1': (300, 0, 800, 30), 'w2': (300, 0, 800, 290)}


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = 0
    names = [line.split()[1] for line in open(run, errors='replace') if line.startswith('WXSHOT ')]
    for name in names:
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB')
        if name in CROP:
            im = im.crop(CROP[name])
        r = os.path.join(ref, name + '.png')
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('wxcheck: frame %s: not as %s' % (name, r))
            bad += 1
    if names != WANT:
        print('wxcheck: frames %s, want %s' % (names, WANT))
        bad += 1
    if not bad:
        print('wxcheck: %d frames %s' % (len(names), 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
