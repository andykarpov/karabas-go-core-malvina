"""Н1.6 n16irc: the frames of «Чат IRC» against ref/<name>.png (--update: written, after a look).

  n16check.py <run output> <shots dir> <ref dir> [--update]

Each N16SHOT line: the window (or the dialog) at x y w h of <name>_000.png; pixel by pixel (the lines' time is fixed:
IRC_CLOCK; the top bar's clock is outside the window). The server's port (a free one each run) is masked: the dialog's
port field (i1, p1), the line "Подключение к localhost:<port>…" (i4: the 8th from the talk's end, p2: the 4th)."""
import os
import sys

from PIL import Image

MASK = {'i1': [(1 + 109, 25 + 48, 80, 24)], 'p1': [(1 + 109, 25 + 48, 80, 24)], 'p2': [(1 + 170 + 48, 25 + 365 - 14, 500, 18)], 'i4': [(1 + 170 + 48, 25 + 293 - 14, 500, 18)]}   # x y w h in the crop


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('N16SHOT '):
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
            print('n16check: %s: no reference' % name)
            bad += 1
            continue
        r = Image.open(rp).convert('RGB')
        if r.size != im.size or r.tobytes() != im.tobytes():
            print('n16check: %s: differs from %s' % (name, rp))
            bad += 1
    if bad:
        sys.exit(1)
    print('n16check: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
