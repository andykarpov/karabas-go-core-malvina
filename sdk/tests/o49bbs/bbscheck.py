"""О49 o49bbs: the frames of «BBS» against ref/<name>.png (--update: written, after a look).

  bbscheck.py <run output> <shots dir> <ref dir> [--update]

Each O49SHOT line: x y w h of <name>_000.png, pixel by pixel; the server's port (b1, b2) and the top bar's clock (b9) masked."""
import os
import sys

from PIL import Image

MASK = {'b1': [(400, 25 + 42 + 240, 160, 20)], 'b2': [(100, 25 + 84, 90, 24)], 'b9': [(600, 0, 200, 24)]}
MASK.update((k, [(600, 0, 200, 24)]) for k in ('b13', 'b14', 'b15', 'b16', 'b17', 'b18', 'c3', 'c4', 'c8', 'd2', 'x1', 'x2', 'x3', 'x4', 'x5', 'x6'))
MASK['x3'] = MASK['x3'] + [(61, 276, 129, 17)]                         # C, GOO: said again each second of the PC
MASK.update((k, MASK[k] + [(61, 164, 129, 18)]) for k in ('x5', 'x6'))
SAME = [('b5', 'b7'), ('b3', 'b11'), ('d8', 'd10')]                    # after the history; blinking there and back


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = 0
    seen = {}
    for line in open(run, errors='replace'):
        if not line.startswith('O49SHOT '):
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
            print('bbscheck: %s: not as %s' % (name, rp))
            bad += 1
    for a, b in SAME:
        if a not in seen or seen[a] != seen.get(b):
            print('bbscheck: %s is not %s' % (b, a))
            bad += 1
    if bad:
        sys.exit(1)
    print('bbscheck: %d frames %s' % (len(seen), 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
