#!/usr/bin/env python3
"""О27 o27look: the frames (LOOKSHOT name: the whole screen) against ref/ (--update: written, after a look).
  lookcheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import re
import sys
from PIL import Image

update = '--update' in sys.argv
run, shots, ref = sys.argv[1:4]
bad = n = 0
for name in re.findall(r'^LOOKSHOT (\S+)$', open(run, errors='replace').read(), re.M):
    im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB')
    p = os.path.join(ref, name + '.png')
    n += 1
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(p)
    elif not os.path.exists(p) or Image.open(p).convert('RGB').tobytes() != im.tobytes():
        print(f'lookcheck: frame {name}: not as {p}')
        bad += 1
if n != 12:
    print(f'lookcheck: {n} frames')
    bad += 1
if bad:
    sys.exit(1)
print(f'lookcheck: {n} frames {"written" if update else "as the references"}')
