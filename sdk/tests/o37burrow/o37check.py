"""О37 o37burrow: the frames of «Норка» against ref/<name>.png (--update: written, after a look).

  o37check.py <run output> <shots dir> <ref dir> [--update]

Each O37SHOT line: the window (or the question) at x y w h of <name>_000.png; pixel by pixel. The servers' ports (free
ones each run) are masked: the address field (b2 .. b9, z1), the start page's addresses (b1) and the Gopher link in the
Gemini page's text is not shown (only its label). The loading strip runs: masked in b7l."""
import os
import sys

from PIL import Image

FIELD = (1 + 202, 25 + 5, 740 - 202 - 44, 26)
STATUS = (1, 25 + 510 - 19, 740, 19)
LINE = (81, 134, 600, 46)     # a download's bar and the line under it
MASK = {'q2': [], 'q3': [], 'q4': [], 'q5': [(15, 61, 316, 26)], 'p4': [], 'd1': [FIELD, LINE], 'd2': [LINE], 'd5': [FIELD, (81, 154, 600, 26)], 'p5': [], 'b1': [FIELD, (1 + 96, 25 + 36 + 56, 400, 3 * 44)], 'b4': [], 'b7l': [FIELD, (1, 25 + 33, 740, 2)],
        'b7h': [FIELD, STATUS], 'b7k': [FIELD, STATUS]}   # b7h, b7k: the link's address (the port) in the status line   # b7l: the strip runs


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('O37SHOT '):
            continue
        name, x, y, w, h = line.split()[1:6]
        x, y, w, h = int(x), int(y), int(w), int(h)
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        for mx, my, mw, mh in MASK.get(name, [FIELD]):
            im.paste((255, 0, 255), (mx, my, mx + mw, my + mh))
        rp = os.path.join(ref, name + '.png')
        n += 1
        if update:
            os.makedirs(ref, exist_ok=True)
            im.save(rp)
            continue
        if not os.path.exists(rp):
            print('o37check: %s: no reference' % name)
            bad += 1
            continue
        r = Image.open(rp).convert('RGB')
        if r.size != im.size or r.tobytes() != im.tobytes():
            print('o37check: %s: differs from %s' % (name, rp))
            bad += 1
    if bad:
        sys.exit(1)
    print('o37check: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
