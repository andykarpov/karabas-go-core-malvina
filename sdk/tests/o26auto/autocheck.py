#!/usr/bin/env python3
"""О26 o26auto: the frames (AUTOSHOT name x y w h) against ref/ (--update: written, after a look).
  autocheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import re
import sys
from PIL import Image

update = '--update' in sys.argv
run, shots, ref = sys.argv[1:4]
bad = n = 0
for name, *r in re.findall(r'^AUTOSHOT (\S+) (\d+) (\d+) (\d+) (\d+)$', open(run, errors='replace').read(), re.M):
    x, y, w, h = map(int, r)
    im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
    p = os.path.join(ref, name + '.png')
    n += 1
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(p)
    elif not os.path.exists(p) or Image.open(p).convert('RGB').tobytes() != im.tobytes():
        print(f'autocheck: frame {name}: not as {p}')
        bad += 1
if n != 8:
    print(f'autocheck: {n} frames')
    bad += 1
if bad:
    sys.exit(1)
print(f'autocheck: {n} frames {"written" if update else "as the references"}')
