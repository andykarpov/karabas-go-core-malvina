"""О46 o46plasma: the frames of «Плазма» against ref/<name>.png (--update: written, after a look).

  o46check.py <run output> <shots dir> <ref dir> [--update]

Each O46SHOT line: x y w h of <name>_000.png, pixel by pixel. The server's port (a free one each run) is masked in p1;
the clock of the top bar in the whole screen's frames. p5 (the server's colours after the orange look) must be p3."""
import os
import sys

from PIL import Image

MASK = {'p1': [(400, 25 + 42 + 80, 140, 20)], 'p9': [(600, 0, 200, 24)]}


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    seen = {}
    for line in open(run, errors='replace'):
        if not line.startswith('O46SHOT '):
            continue
        name, x, y, w, h = line.split()[1:6]
        x, y, w, h = int(x), int(y), int(w), int(h)
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        for mx, my, mw, mh in MASK.get(name, []):
            im.paste((255, 0, 255), (mx, my, mx + mw, my + mh))
        seen[name] = im.tobytes()
        rp = os.path.join(ref, name + '.png')
        n += 1
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(rp)
            continue
        if not os.path.exists(rp):
            print('o46check: %s: no reference' % name)
            bad += 1
            continue
        r = Image.open(rp).convert('RGB')
        if r.size != im.size or r.tobytes() != im.tobytes():
            print('o46check: %s: differs from %s' % (name, rp))
            bad += 1
    if seen.get('p3') != seen.get('p5') or 'p3' not in seen:
        print('o46check: p5 is not p3: the picture drawn again is another one')
        bad += 1
    if bad:
        sys.exit(1)
    print('o46check: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
