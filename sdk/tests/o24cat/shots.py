#!/usr/bin/env python3
"""О24 o24cat: the frames of catmain.c against ref/ (--update: written, after a look); the top bar's clock masked.
  shots.py <run output> <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image

run, shots, ref = sys.argv[1:4]
bad = n = 0
for line in open(run, errors='replace'):
    if not line.startswith('CATSHOT '):
        continue
    name = line.split()[1]
    im = Image.open(f'{shots}/{name}_000.png').convert('RGB')
    im.paste((255, 0, 255), (735, 0, 800, 25))
    rp = f'{ref}/{name}.png'
    n += 1
    if '--update' in sys.argv:
        im.save(rp, optimize=True)
    elif not os.path.exists(rp) or Image.open(rp).convert('RGB').tobytes() != im.tobytes():
        print(f'shots: {name}: not as {rp}')
        bad += 1
if bad:
    sys.exit(1)
print(f'{n} frames ' + ('written as the references' if '--update' in sys.argv else 'as the references, pixel by pixel'))
