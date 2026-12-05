#!/usr/bin/env python3
"""О4.4 o4bake: the frames the emulator took, by the lines "BAKECASE name same|either" of the run.
same: every frame of the change is the frame before it, but for the rounding of a baked shadow to
RGB565 (R, B 7, G 3). either: every frame is the one before or the one after (with that rounding), and
those two differ.   bakecheck.py <shots dir> <run output>"""
import sys, os
import numpy as np
from PIL import Image

TOL = np.array([7, 3, 7])
d, out = sys.argv[1], sys.argv[2]


def load(name):
    return np.asarray(Image.open(os.path.join(d, name)).convert('RGB')).astype(np.int16)


def close(a, b):
    return bool((np.abs(a - b) <= TOL).all())


def frames(name):
    k, r = 0, []
    while os.path.exists(os.path.join(d, '%s_%03d.png' % (name, k))):
        r.append(load('%s_%03d.png' % (name, k)))
        k += 1
    return r


bad = 0
cases = [l.split()[1:3] for l in open(out, errors='replace') if l.startswith('BAKECASE ')]
if not cases:
    print('bakecheck: no BAKECASE lines'); sys.exit(1)
for name, kind in cases:
    fr = frames(name)
    ref = load(name + 'ref_000.png')
    if len(fr) < 60:
        print('bakecheck: %s: %d frames' % (name, len(fr))); bad += 1; continue
    if kind == 'same':
        wrong = [i for i, f in enumerate(fr) if not close(f, ref)]
        diff = max(int(np.abs(f - ref).max()) for f in fr)
        print('bakecheck: %s: %d frames of a raise where nothing moves, %s (largest difference %d)' %
              (name, len(fr), 'all as before' if not wrong else 'frames %s differ' % wrong, diff))
        bad += bool(wrong)
    else:
        end = load(name + 'end_000.png')
        if close(ref, end):
            print('bakecheck: %s: the picture did not change' % name); bad += 1; continue
        wrong = [i for i, f in enumerate(fr) if not close(f, ref) and not close(f, end)]
        changed = [i for i, f in enumerate(fr) if close(f, end)]
        print('bakecheck: %s: %d frames of a raise, %s' % (name, len(fr),
              'each before or after (after from frame %d)' % changed[0] if not wrong and changed else 'frames %s half done' % wrong if wrong else 'never after'))
        bad += bool(wrong) or not changed
sys.exit(1 if bad else 0)
