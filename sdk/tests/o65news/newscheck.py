"""О65 o65news: the frames of «Новости» against ref/<name>.png (--update: written, after a look).

  newscheck.py <run output> <shots dir> <ref dir> [--update]

Each O65SHOT line: x y w h of <name>_000.png, pixel by pixel."""
import os
import sys

from PIL import Image


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('O65SHOT '):
            continue
        name, x, y, w, h = line.split()[1:6]
        x, y, w, h = int(x), int(y), int(w), int(h)
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        n += 1
        rp = os.path.join(ref, name + '.png')
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(rp)
        elif not os.path.exists(rp) or Image.open(rp).convert('RGB').tobytes() != im.tobytes():
            print('newscheck: %s: not as %s' % (name, rp))
            bad += 1
    if bad or not n:
        sys.exit(1)
    print('newscheck: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
