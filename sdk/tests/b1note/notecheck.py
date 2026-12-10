#!/usr/bin/env python3
"""Б1.2 b1note: Notepad's frames and its notepad.cfg against the references (--update: written, after a look).

  notecheck.py <run output> <shots dir> <ref dir> [--update]

NOTESHOT <name> x y w h: <shots>/<name>_000.png cropped to it = <ref>/<name>.png; NOTECFG lines = <ref>/notepad.cfg."""
NFRAMES = 9
import os
import sys
from PIL import Image


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad, n, cfg = 0, 0, []
    for line in open(run, errors='replace'):
        if line.startswith('NOTECFG '):
            cfg.append(line[8:].rstrip('\n'))
        if not line.startswith('NOTESHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('notecheck: frame %s: not as %s' % (name, r))
            bad += 1
    rc = os.path.join(ref, 'notepad.cfg')
    text = '\n'.join(cfg) + '\n'
    if update:
        open(rc, 'w').write(text)
    elif not os.path.exists(rc) or open(rc).read() != text:
        print('notecheck: notepad.cfg not as %s:\n%s' % (rc, text))
        bad += 1
    if n != NFRAMES or not cfg:
        print('notecheck: %d frames, %d lines of notepad.cfg' % (n, len(cfg)))
        bad += 1
    if not bad:
        print('notecheck: %d frames and notepad.cfg %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
