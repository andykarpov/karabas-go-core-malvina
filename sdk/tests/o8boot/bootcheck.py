#!/usr/bin/env python3
"""О8.5 o8boot: the whole screens of the start (BOOTSHOT) against ref/<name>.png (--update: written, after a look).
   bootcheck.py <run output> <shots dir> <ref dir> <frames wanted> [--update]"""
import os
import sys
from PIL import Image, ImageChops


VER = (300, 408, 500, 432)              # О55: the version's line in b3, b4: the number changes with each release, so not against ref/


def version_line(shots):
    """drawn at the first step (b3 not as b2 there), centred, left alone by the second (b4 as b3)"""
    f = {k: Image.open(os.path.join(shots, k + '_000.png')).convert('RGB').crop(VER) for k in ('b2', 'b3', 'b4')}
    box = ImageChops.difference(f['b2'], f['b3']).getbbox()
    if not box or not 60 <= box[2] - box[0] <= 140 or not 9 <= box[3] - box[1] <= 16 or abs(box[0] + box[2] - 200) > 4:
        print('bootcheck: the version in b3: %s in %s' % (box, VER))
        return 1
    if f['b3'].tobytes() != f['b4'].tobytes():
        print('bootcheck: the version in b4: not as in b3')
        return 1
    return 0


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
        if name in ('b3', 'b4'):
            im.paste((0, 0, 0), VER)
        n += 1
        if update:
            im.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != im.tobytes():
            print('bootcheck: frame %s: not as %s' % (name, r))
            bad += 1
    bad += version_line(shots)
    if n != int(want):
        print('bootcheck: %d frames, want %s' % (n, want))
        bad += 1
    if not bad:
        print('bootcheck: %d frames %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
