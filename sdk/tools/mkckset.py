#!/usr/bin/env python3
"""О21.5: the pieces' file of Checkers (checkers.set, packed by gamepak.py into /disk/System/Games/checkers.pak) for apps/checkers/checkers.c.

  mkckset.py <fabirovsky.png> <flat.png> <wide_crown.png> <out>

Each PNG (docs/sketches/o21_checkers.py --emit): man, king white, then black: 50 x 50 in a row, under them 40 x 40 (the
10 x 10 board) and 22 x 22. The file: "MVCHECK1", big-endian u16 sets, 50, 40, 22; then per set the three rows' pixels,
ARGB4444 big-endian."""
import struct
import sys
from PIL import Image

SIZES = (50, 40, 22)


def pixels(im):
    d = im.tobytes()
    return b''.join(struct.pack('>H', (d[i + 3] >> 4) << 12 | (d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4) for i in range(0, len(d), 4))


def main():
    sets, out = sys.argv[1:-1], sys.argv[-1]
    b = b'MVCHECK1' + struct.pack('>4H', len(sets), *SIZES)
    for f in sets:
        im = Image.open(f).convert('RGBA')
        assert im.size == (200, 112), im.size
        y = 0
        for n in SIZES:
            b += pixels(im.crop((0, y, 4 * n, y + n)))
            y += n
    open(out, 'wb').write(b)


if __name__ == '__main__':
    main()
