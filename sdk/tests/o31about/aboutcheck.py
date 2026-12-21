#!/usr/bin/env python3
"""О31 o31about: the frames of the windows (ABOUTSHOT name x y w h) against ref/ (--update: written, after a look).
  aboutcheck.py <run output> <shots dir> <ref dir> <how many> [--update]"""
import os
import re
import sys
from PIL import Image

update = '--update' in sys.argv
run, shots, ref, want = sys.argv[1:5]
bad, seen = 0, set()
for name, *r in re.findall(r'^ABOUTSHOT (\S+) (\d+) (\d+) (\d+) (\d+)$', open(run, errors='replace').read(), re.M):
    x, y, w, h = map(int, r)
    im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
    p = os.path.join(ref, name + '.png')
    seen.add(name)
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(p)
        continue
    was = Image.open(p).convert('RGB') if os.path.exists(p) else None
    if was is None or was.size != im.size or was.tobytes() != im.tobytes():
        im.save(os.path.join(shots, 'now_' + name + '.png'))
        print(f'aboutcheck: {name}: not as {p}')
        bad += 1
if len(seen) != int(want):
    print(f'aboutcheck: {len(seen)} windows of {want}')
    bad += 1
if bad:
    sys.exit(1)
print(f'aboutcheck: {len(seen)} windows {"written" if update else "as the references"}')
