"""Н1.5 n15net: the frames of «Настройки» — Сеть and its dialog against ref/<name>.png (--update: written, after a look).

  n15check.py <run output> <shots dir> <ref dir> [--update]

Each N15SHOT line: the window (or the dialog) at x y w h of <name>_000.png. The page's last line (the time over SNTP:
the PC's clock) is masked; on «Дата и время» (s8, s9) the fields and the result's line."""
import os
import sys

from PIL import Image

MASK = {k: [(190 + 1, 25 + 190 + 106, 460, 22)] for k in ('s1', 's5', 's7')}   # x y w h in the window
# Н1.6 «Дата и время»: the date and time fields (the PC's clock), the result's line (s9)
MASK['s8'] = [(1 + 190 + 140, 25 + 50, 230, 60)]
MASK['s9'] = MASK['s8'] + [(1 + 190 + 300, 25 + 50 + 66, 180, 22)]


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('N15SHOT '):
            continue
        name, x, y, w, h = line.split()[1:6]
        x, y, w, h = int(x), int(y), int(w), int(h)
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        for mx, my, mw, mh in MASK.get(name, []):
            im.paste((255, 0, 255), (mx, my, mx + mw, my + mh))
        rp = os.path.join(ref, name + '.png')
        n += 1
        if update:
            im.save(rp)
            continue
        if not os.path.exists(rp):
            print('n15check: %s: no reference' % name)
            bad += 1
            continue
        r = Image.open(rp).convert('RGB')
        if r.size != im.size or r.tobytes() != im.tobytes():
            print('n15check: %s: differs from %s' % (name, rp))
            bad += 1
    if bad:
        sys.exit(1)
    print('n15check: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
