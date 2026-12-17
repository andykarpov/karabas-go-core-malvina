#!/usr/bin/env python3
"""Н2.3 n23play: the windows' frames (PLAYSHOT name x y w h moving) against ref/<name>.png; a playing window's time
line (the times, the slider, the progress, the buffer: 90..72 above the body's bottom) blanked: when it is shot is
not exact.   n23check.py <output> <shots dir> <ref dir> [--update]"""
import os
import sys
from PIL import Image

out, shots, ref = sys.argv[1:4]
update = '--update' in sys.argv
bad = n = 0
for line in open(out, errors='replace'):
    if not line.startswith('PLAYSHOT '):
        continue
    name, x, y, w, h, moving = line.split()[1:7]
    x, y, w, h = int(x), int(y), int(w), int(h)
    win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x - 1, y - 25, x + w + 1, y + h + 1))
    if moving == '1':
        body = 242 if h >= 242 else 170
        win.paste((255, 0, 255), (1, 25 + body - 92, w + 1, 25 + body - 70))
        win.paste((255, 0, 255), (78, 62, w + 1, 82))   # О16: «узор N из M, строка K» moves with the song too
    if name == 'z8':   # О18: paused after 1.5 s of a stream from the PC: the bar's fill moves a pixel or two by the PC's timing
        win.paste((255, 0, 255), (56, 181, 364, 191))
    r = os.path.join(ref, name + '.png')
    n += 1
    if update:
        win.save(r)
        continue
    if not os.path.exists(r) or Image.open(r).size != win.size or Image.open(r).convert('RGB').tobytes() != win.tobytes():
        print('n23check: frame %s: not as %s' % (name, r))
        bad += 1
print('n23check: %d frames %s' % (n, 'written' if update else 'as the references' if not bad else 'compared'))
sys.exit(1 if bad else 0)
