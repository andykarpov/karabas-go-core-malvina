#!/usr/bin/env python3
"""О67 o67zx: zxhost (zxpic.c on the PC, with the sanitizers) on gen.py's random files against want.txt, and on broken ones.

  zxcheck.py <zxhost> <files dir> <gen.py all's output> <want.txt> [--update]
want.txt: name, width, height, doubled, CRC of the RGB565 rows; compared with moroz1999/zx-image by hand on 2026-12-27 (the same files with
no FLASH bits: it makes an animation of them)."""
import os
import random
import subprocess
import sys
import zlib


def run(host, path, name=None):
    r = subprocess.run([host, path] + ([name] if name else []), capture_output=True)
    if r.returncode not in (0, 2):
        print('zxcheck: %s: exit %d\n%s' % (name or path, r.returncode, r.stderr.decode(errors='replace')[-1500:]))
        sys.exit(1)
    return r


def main():
    host, d, names, want = sys.argv[1:5]
    names = [ln.split()[1] for ln in open(names)]
    got = []
    for n in names:
        r = run(host, os.path.join(d, n))
        head, _, px = r.stdout.partition(b'\n')
        w, h, twice = map(int, head.split()) if r.returncode == 0 else (0, 0, 0)
        if len(px) != w * h * 2:
            print('zxcheck: %s: %d bytes of %d x %d' % (n, len(px), w, h))
            sys.exit(1)
        got.append('%s %d %d %d %08x' % (n, w, h, twice, zlib.crc32(px)))
    if '--update' in sys.argv:
        open(want, 'w').write('\n'.join(got) + '\n')
    old = open(want).read().split('\n')[:-1]
    bad = [g for g, o in zip(got, old) if g != o]
    if bad or len(got) != len(old):
        print('zxcheck: not as want.txt: %s' % bad)
        sys.exit(1)
    R, n, tmp = random.Random(1), 0, os.path.join(d, 'broken')
    for name in ('a.sca', '4.sxg', '8.sxg', 'a.grf', '9.ch$', '18.ch$', 'a.mg1'):       # headers with a say in the sizes
        src = open(os.path.join(d, name), 'rb').read()
        for k in range(12):
            b = bytearray(src)
            if k < 6:
                for _ in range(R.randrange(1, 4)):
                    b[R.randrange(16)] = R.choice((0, 1, 4, 255, R.randrange(256)))
            else:
                del b[(0, 1, 6, 15, 130, len(b) - 1)[k - 6]:]
            open(tmp, 'wb').write(b)
            if run(host, tmp, name).returncode == 0 and k >= 6 and (name, k) != ('a.sca', 11):    # its first frame is whole
                print('zxcheck: %s cut to %d bytes: taken' % (name, len(b)))
                sys.exit(1)
            n += 1
    for name, size in (('a.scr', 6911), ('a.img', 1474560), ('a.txt', 6912), ('noext', 6912), ('a.scrx', 6912), ('a.sc', 6912)):
        open(tmp, 'wb').write(bytes(size))
        if run(host, tmp, name).returncode != 2:
            print('zxcheck: %s of %d bytes: taken' % (name, size))
            sys.exit(1)
        n += 1
    print('zxcheck: %d kinds as want.txt, %d broken files' % (len(got), n))


if __name__ == '__main__':
    main()
