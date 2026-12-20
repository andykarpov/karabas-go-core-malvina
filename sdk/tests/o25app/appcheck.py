#!/usr/bin/env python3
"""О25.4 o25app: the frames of Devices.mvx against ref/ (--update: written, after a look); what it sent.
  appcheck.py <run output> <shots dir> <ref dir> <midi.txt> <pc.txt> <matrix.txt> [--update]      (old core: no last three)"""
import os
import re
import sys
from PIL import Image

args = [a for a in sys.argv[1:] if a != '--update']
update = '--update' in sys.argv
run, shots, ref = args[:3]
bad, n = 0, 0


def wrong(s):
    global bad
    bad += 1
    print('appcheck: ' + s)


text = open(run, errors='replace').read()
for name, *r in re.findall(r'^APPSHOT (\S+) (\d+) (\d+) (\d+) (\d+)$', text, re.M):
    x, y, w, h = map(int, r)
    im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
    if name in ('midi1', 'midi2', 'midi3'):     # the times of the messages
        im.paste((255, 255, 255), (20, 192, 76, 338))
    p = os.path.join(ref, name + '.png')
    n += 1
    if update:
        os.makedirs(ref, exist_ok=True)
        im.save(p)
    elif not os.path.exists(p) or Image.open(p).convert('RGB').tobytes() != im.tobytes():
        wrong(f'frame {name}: not as {p}')
if n != (2 if len(args) < 4 else 11):
    wrong(f'{n} frames')
if len(args) > 3:
    rd = lambda f: ' '.join(open(f).read().split())
    synth, pc, mtx = map(rd, args[3:6])
    want = ('90 3C 64 90 3F 5A 90 43 60 E0 00 48 B0 40 7F C0 05 80 43 00'   # sent on (no clock, no SysEx)
            ' B0 40 00 B0 7B 00'                                            # "hear" off: ended
            ' 92 24 41 92 53 42 90 3C 60 90 40 60 90 43 60 80 3C 00 80 40 00 80 43 00'
            ' B2 40 00 B2 7B 00'                                            # the tab left
            ' 93 30 30 B3 40 00 B3 7B 00'                                   # Ctrl+W
            ' B0 7B 00 B2 7B 00 B3 7B 00')                                  # the system's own at its end
    if synth != want:
        wrong(f'the synth\n  got  {synth}\n  want {want}')
    if pc != '90 3C 60 90 40 60 90 43 60 80 3C 00 80 40 00 80 43 00':
        wrong(f'the PC got {pc}')

    def frame(px):
        o = []
        for half in (0, 1):
            for y in range(8):
                p = px[16 * y + 8 * half:][:8]
                for k, c in ((0, (1, 2)), (8, (2, 3))):
                    o.append('62 %04X' % ((half * 16 + k + y) << 8 | sum(1 << x for x in range(8) if p[x] in c)))
        return ' '.join(o)
    px = [0] * 128
    for k in range(8):
        px[17 * k] = 1
    px[15], px[127] = 3, 2
    for what, s in (('the drawing', frame(px) + ' 60 00F6'), ('all yellow', frame([2] * 128) + ' 60 0002'), ('wiped', frame([0] * 128) + ' 60 0002')):
        if s not in mtx:
            wrong(f'the matrix never got {what}')
    if not mtx.endswith('60 0009'):
        wrong('the matrix not given back')
    if not re.search(r'^ok$', text, re.M):
        wrong('the port: "ok" never sent')
if bad:
    sys.exit(1)
print(f'appcheck: {n} frames {"written" if update else "as the references"}' + (', the synth, the PC, the matrix, the port got theirs' if len(args) > 3 else ' (an old core)'))
