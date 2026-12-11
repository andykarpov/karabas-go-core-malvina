#!/usr/bin/env python3
"""Б1.6 b1chars: the character map's frames and its charmap.cfg against the references (--update: written, after a look).

  charcheck.py <run output> <shots dir> <ref dir> [--update]

CHSHOT <name> x y w h: <shots>/<name>_000.png cropped to it = <ref>/<name>.png; CMCFG lines = <ref>/charmap.cfg."""
import os
import sys
from PIL import Image


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad, n, cfg = 0, 0, []
    for line in open(run, errors='replace'):
        if line.startswith('CMCFG '):
            cfg.append(line[6:].rstrip('\n'))
        if not line.startswith('CHSHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('charcheck: frame %s: not as %s' % (name, r))
            bad += 1
    rc = os.path.join(ref, 'charmap.cfg')
    text = '\n'.join(cfg) + '\n'
    if update:
        open(rc, 'w').write(text)
    elif not os.path.exists(rc) or open(rc).read() != text:
        print('charcheck: charmap.cfg not as %s:\n%s' % (rc, text))
        bad += 1
    if n != 6 or not cfg:
        print('charcheck: %d frames, %d lines of charmap.cfg' % (n, len(cfg)))
        bad += 1
    if not bad:
        print('charcheck: %d frames and charmap.cfg %s' % (n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
