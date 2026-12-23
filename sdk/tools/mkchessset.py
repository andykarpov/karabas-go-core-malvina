#!/usr/bin/env python3
"""О21.4: the chess pieces' file (chess.set, packed by gamepak.py into /disk/System/Games/chess.pak) for apps/chess/chess.c.

  mkchessset.py <merida.png> <mpchess.png> <papercut.png> <out>

Each PNG (docs/sketches/o21_chess.py --emit): 12 pieces 50 x 50 in a row, under them the same 22 x 22: K Q R B N P white,
then black. The file: "MVCHESS1", big-endian u16 sets, 50, 22, 0; then per set the big row's pixels (600 x 50), the small
row's (264 x 22), ARGB4444 big-endian."""
import struct
import sys
from PIL import Image

BIG, SMALL = 50, 22


def pixels(im):
    d = im.tobytes()
    return b''.join(struct.pack('>H', (d[i + 3] >> 4) << 12 | (d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4) for i in range(0, len(d), 4))


def main():
    sets, out = sys.argv[1:-1], sys.argv[-1]
    b = b'MVCHESS1' + struct.pack('>4H', len(sets), BIG, SMALL, 0)
    for f in sets:
        im = Image.open(f).convert('RGBA')
        assert im.size == (12 * BIG, BIG + SMALL), im.size
        b += pixels(im.crop((0, 0, 12 * BIG, BIG))) + pixels(im.crop((0, BIG, 12 * SMALL, BIG + SMALL)))
    open(out, 'wb').write(b)


if __name__ == '__main__':
    main()
