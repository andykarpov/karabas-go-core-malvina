"""Н3.3 n33audius: the whole screen's frames of «Audius» against ref/<name>.png (--update: written, after a look).

  n33check.py <run output> <shots dir> <ref dir> [--update]

Each AUDSHOT line: <name>_000.png, 800 x 600 (the menus, «Об Audius» and the full screen go past the window), pixel by
pixel, taken when the screen was still (audmain.c settle). The made-up API answers at the PC's pace, so masked: the top
bar's clock, the bar's place (its time and slider: where the pause caught it), a2's meters (it plays); f1 «Загрузка
списка…» and f2 «Подключение…» are moments of that race: copied to look at, not compared. AUDSERIES <prefix> <n>:
n frames in a row (a track started: ui built anew twice), the list's white in each (OS-API 82: never ui's blank page;
a guard only: before 82 the blank lasted less than a frame, caught now and then)."""
import os
import sys

from PIL import Image

CLOCK = (720, 0, 800, 25)
MASKS = {'a2': [(95, 526, 740, 550), (640, 470, 800, 520)], 'e1': [(115, 566, 745, 592)]}
PLACE = (95, 526, 740, 550)             # the window's bar's place (the others)
LOOK = ('f1', 'f2')
SERIES_WHITE = (300, 350, 390, 430)      # rows 4..7 of the list at x 600: white, ui's page (247) when blank


def main():
    run, shots, ref = sys.argv[1:4]
    update = '--update' in sys.argv
    bad = n = 0
    for line in open(run, errors='replace'):
        if line.startswith('AUDSERIES '):        # OS-API 82: the window never blank (ui's page over the list)
            pre, k = line.split()[1], int(line.split()[2])
            for i in range(k):
                im = Image.open(os.path.join(shots, '%s_%03d.png' % (pre, i))).convert('RGB')
                if any(im.getpixel((600, y)) != (255, 255, 255) for y in SERIES_WHITE):
                    print('n33check: %s_%03d: the list blank' % (pre, i))
                    bad += 1
            continue
        if not line.startswith('AUDSHOT '):
            continue
        name = line.split()[1]
        if name in LOOK:
            continue
        im = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB')
        im.paste((255, 0, 255), CLOCK)
        for m in MASKS.get(name, [PLACE]):
            im.paste((255, 0, 255), m)
        rp = os.path.join(ref, name + '.png')
        n += 1
        if update:
            im.save(rp, optimize=True)
            continue
        if not os.path.exists(rp):
            print('n33check: %s: no reference' % name)
            bad += 1
            continue
        r = Image.open(rp).convert('RGB')
        if r.size != im.size or r.tobytes() != im.tobytes():
            print('n33check: %s: differs from %s' % (name, rp))
            bad += 1
    if bad:
        sys.exit(1)
    print('n33check: %d frames %s' % (n, 'written as the references' if update else 'as the references, pixel by pixel'))


if __name__ == '__main__':
    main()
