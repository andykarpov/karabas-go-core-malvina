#!/usr/bin/env python3
"""Б1.5 b1mon: the monitor's frames and its monitor.cfg against the references (--update: written, after a look).

  moncheck.py <run output> <shots dir> <ref dir> [--update]

MONSHOT <name> x y w h: <shots>/<name>_000.png cropped to it = <ref>/<name>.png; MONCFG lines = <ref>/monitor.cfg."""
import os
import sys
from PIL import Image

FRAMES = 7


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad, n, cfg = 0, 0, []
    for line in open(run, errors='replace'):
        if line.startswith('MONCFG '):
            cfg.append(line[7:].rstrip('\n'))
        if not line.startswith('MONSHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            os.makedirs(ref, exist_ok=True)
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('moncheck: frame %s: not as %s' % (name, r))
            bad += 1
    rc = os.path.join(ref, 'monitor.cfg')
    if update:
        open(rc, 'w').write('\n'.join(cfg) + '\n')
    elif not os.path.exists(rc) or open(rc).read() != '\n'.join(cfg) + '\n':
        print('moncheck: monitor.cfg not as %s: %s' % (rc, cfg))
        bad += 1
    if n != FRAMES:
        print('moncheck: %d frames, not %d' % (n, FRAMES))
        bad += 1
    if bad:
        return 1
    print('moncheck: %d frames (the processes, with the tasks and the menu, the load, the disks, the system\'s selected, '
          'the question, by the name) and monitor.cfg %s' % (n, 'written' if update else 'the same as the references'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
