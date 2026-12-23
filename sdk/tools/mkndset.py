#!/usr/bin/env python3
"""О21.8: the boards', pieces' and dice's file of Nardy (nardy.set, packed by gamepak.py into /disk/System/Games/nardy.pak) for apps/nardy/nardy.c.

  mkndset.py <classic.png> <contemporary.png> <wooden.png> <out>

Each PNG (docs/sketches/o21_nardy.py --emit): the pieces' strip 444 x 100 at the top (row 0: white, black, the two half
seen 32 x 32, the two 22 x 22, the two 13 x 13; row 32: the dice 34 x 34, 1 .. 6 of white, of black; row 66: the same, spent), under it, but for
the wooden set (which lies on the classic board), the board 520 x 400. The file: "MVNARDY1", big-endian u16 sets, 444, 100, 0; per
set its strip, ARGB4444 big-endian; then the two boards (classic, contemporary), RGB565 big-endian."""
import struct
import sys
from PIL import Image


def argb(im):
    d = im.tobytes()
    return b''.join(struct.pack('>H', (d[i + 3] >> 4) << 12 | (d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4) for i in range(0, len(d), 4))


def rgb(im):
    d = im.convert('RGB').tobytes()
    return b''.join(struct.pack('>H', (d[i] >> 3) << 11 | (d[i + 1] >> 2) << 5 | d[i + 2] >> 3) for i in range(0, len(d), 3))


def main():
    sets, out = sys.argv[1:-1], sys.argv[-1]
    strips, boards = b'', b''
    for f in sets:
        im = Image.open(f).convert('RGBA')
        assert im.size in ((520, 500), (444, 100)), im.size
        strips += argb(im.crop((0, 0, 444, 100)))
        if im.height > 100:
            boards += rgb(im.crop((0, 100, 520, 500)))
    assert len(boards) == 2 * 520 * 400 * 2
    open(out, 'wb').write(b'MVNARDY1' + struct.pack('>4H', len(sets), 444, 100, 0) + strips + boards)


if __name__ == '__main__':
    main()
