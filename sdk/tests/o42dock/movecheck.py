#!/usr/bin/env python3
"""О42 o42dock: the frames (MOVESHOT name: the whole screen) against ref/ (--update: written, after a look).
  movecheck.py <run output> <shots dir> <ref dir> [--update]"""
import os
import re
import sys
from PIL import Image

N = 8
update = '--update' in sys.argv
run, shots, ref = sys.argv[1:4]
bad = 0
names = re.findall(r'^MOVESHOT (\S+)$', open(run, errors='replace').read(), re.M)
for name in names:
    p, q = os.path.join(shots, name + '_000.png'), os.path.join(ref, name + '.png')
    if not os.path.exists(p):
        print(f'movecheck: no frame {name}')
        bad += 1
        continue
    im = Image.open(p).convert('RGB')
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(q)
    elif not os.path.exists(q) or Image.open(q).convert('RGB').tobytes() != im.tobytes():
        print(f'movecheck: frame {name}: not as {q}')
        bad += 1
if len(names) != N:
    print(f'movecheck: {len(names)} frames, not {N}')
    bad += 1
if bad:
    sys.exit(1)
print(f'movecheck: {N} frames {"written" if update else "as the references"}')
