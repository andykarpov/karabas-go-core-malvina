#!/usr/bin/env python3
"""Б1.7 b1shot: the pictures taken against the emulator's frames, the program's frames and its screenshot.cfg against
the references (--update: written, after a look).

  shotcheck.py <run output> <shots dir> <files dir> <ref dir> [--update]

SAME <file> <frame> x y w h m: <files>/<file> (PNG or 24-bit BMP) = <shots>/<frame>_000.png at x, y as RGB565 shows
it, m pixels in from the edges left out; SHOT <name> x y w h: the frame cropped = <ref>/<name>.png; CFG lines =
<ref>/screenshot.cfg."""
import os
import sys
from PIL import Image


def rgb565(im):
    """The colours as the screen's RGB565 (5 / 6 bits, repeated into 8, as the emulator writes its frames)."""
    def q(v, b):
        v >>= 8 - b
        return (v << (8 - b)) | (v >> (2 * b - 8))
    r, g, b = im.convert('RGB').split()
    return Image.merge('RGB', (r.point(lambda v: q(v, 5)), g.point(lambda v: q(v, 6)), b.point(lambda v: q(v, 5))))


def main():
    run, shots, files, ref = sys.argv[1:5]
    update = '--update' in sys.argv
    bad, n, same, cfg = 0, 0, 0, []
    for line in open(run, errors='replace'):
        w = line.split()
        if line.startswith('CFG '):
            cfg.append(line[4:].rstrip('\n'))
        elif line.startswith('SAME '):
            f, fr, x, y, cw, ch, m = w[1], w[2], *map(int, w[3:8])
            p = os.path.join(files, f)
            if not os.path.exists(p):
                print('shotcheck: %s not taken out of the disk' % f)
                bad += 1
                continue
            got = rgb565(Image.open(p))
            want = rgb565(Image.open(os.path.join(shots, fr + '_000.png')))
            if got.size != (cw, ch) and got.size != (800, 600):   # a whole screen: its part at x, y
                print('shotcheck: %s is %dx%d, not %dx%d' % (f, *got.size, cw, ch))
                bad += 1
                continue
            ox, oy = (x, y) if got.size == (800, 600) and (cw, ch) != (800, 600) else (0, 0)
            a = got.crop((ox + m, oy + m, ox + cw - m, oy + ch - m)).tobytes()
            b = want.crop((x + m, y + m, x + cw - m, y + ch - m)).tobytes()
            if a != b:
                diff = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
                print('shotcheck: %s not as the frame %s at %d,%d %dx%d: %d pixels differ' % (f, fr, x, y, cw, ch, diff))
                bad += 1
            same += 1
        elif line.startswith('SHOT '):
            name, x, y, cw, ch = w[1], *map(int, w[2:6])
            win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + cw, y + ch))
            r = os.path.join(ref, name + '.png')
            n += 1
            if update:
                win.save(r)
            elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
                print('shotcheck: frame %s: not as %s' % (name, r))
                bad += 1
    rc = os.path.join(ref, 'screenshot.cfg')
    text = '\n'.join(cfg) + '\n'
    if update:
        open(rc, 'w').write(text)
    elif not os.path.exists(rc) or open(rc).read() != text:
        print('shotcheck: screenshot.cfg not as %s:\n%s' % (rc, text))
        bad += 1
    if n != 5 or same != 11 or not cfg:
        print('shotcheck: %d frames, %d pictures compared, %d lines of screenshot.cfg' % (n, same, len(cfg)))
        bad += 1
    if not bad:
        print('shotcheck: %d pictures as the screen, %d frames and screenshot.cfg %s' % (same, n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
