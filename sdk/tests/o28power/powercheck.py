#!/usr/bin/env python3
"""О28 o28power: the frames (the files *.png of the directory) against ref/ (--update: written, after a look); the clock and
what is not the test's own is the same in each run (--rtc).   powercheck.py <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image

update = '--update' in sys.argv
shots, ref = sys.argv[1:3]
NAMES = 'menu ask waits safe safedark hung off safe-en disk rom romsafe'.split()
bad = 0
for n in NAMES:
    s, p = os.path.join(shots, n + '.png'), os.path.join(ref, n + '.png')
    if not os.path.exists(s):
        print(f'powercheck: no frame {n}')
        bad += 1
        continue
    im = Image.open(s).convert('RGB')
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(p)
    elif not os.path.exists(p) or Image.open(p).convert('RGB').tobytes() != im.tobytes():
        print(f'powercheck: frame {n}: not as {p}')
        bad += 1
if bad:
    sys.exit(1)
print(f'powercheck: {len(NAMES)} frames {"written" if update else "as the references"}')
