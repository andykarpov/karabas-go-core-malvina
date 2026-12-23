#!/usr/bin/env python3
"""О21.7: the stones' file of Gomoku (gomoku.set, packed by gamepak.py into /disk/System/Games/gomoku.pak) for apps/gomoku/gomoku.c.

  mkgmset.py <kigo.png> <shudan.png> <scribble.png> <out>

Each PNG (docs/sketches/o21_gomoku.py --emit): 12 stones 26 x 26 in a row (5 black, 5 white, black and white half seen),
under them the two 22 x 22. The file: "MVGOMOK1", big-endian u16 sets, 26, 22, 0; then per set the two rows' pixels,
ARGB4444 big-endian."""
import struct
import sys
from PIL import Image


def pixels(im):
    d = im.tobytes()
    return b''.join(struct.pack('>H', (d[i + 3] >> 4) << 12 | (d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4) for i in range(0, len(d), 4))


def main():
    sets, out = sys.argv[1:-1], sys.argv[-1]
    b = b'MVGOMOK1' + struct.pack('>4H', len(sets), 26, 22, 0)
    for f in sets:
        im = Image.open(f).convert('RGBA')
        assert im.size == (312, 48), im.size
        b += pixels(im.crop((0, 0, 312, 26))) + pixels(im.crop((0, 26, 44, 48)))
    open(out, 'wb').write(b)


if __name__ == '__main__':
    main()
