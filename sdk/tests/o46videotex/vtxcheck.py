"""О46 o46videotex: the frames of «Видеотекс» against ref/<name>.png (--update: written, after a look).

  vtxcheck.py <run output> <shots dir> <ref dir> [--update]

Each O46SHOT line: x y w h of <name>_000.png, pixel by pixel; the server's port (v1) and the top bar's clock (v8) masked."""
import os
import sys

from PIL import Image

MASK = {'v1': [(400, 25 + 42 + 160, 140, 20)], 'v8': [(600, 0, 200, 24)]}
SAME = [('v3', 'v5'), ('v3', 'v9'), ('v3', 'v13')]     # hidden again; the width, the colours there and back


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = 0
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
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(rp)
        elif not os.path.exists(rp) or Image.open(rp).convert('RGB').tobytes() != im.tobytes():
            print('vtxcheck: %s: not as %s' % (name, rp))
            bad += 1
    for a, b in SAME:
        if a not in seen or seen[a] != seen.get(b):
            print('vtxcheck: %s is not %s' % (b, a))
            bad += 1
    if bad:
        sys.exit(1)
    print('vtxcheck: %d frames %s' % (len(seen), 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
