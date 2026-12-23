#!/usr/bin/env python3
"""О21.9: the marks' file of «Крестики-нолики» (tictac.set, packed by gamepak.py into /disk/System/Games/tictac.pak) for apps/tictac/tictac.c.

  mkttset.py <marks.png> <out>

The PNG (docs/sketches/o21_tictac.py --emit), 520 x 600: 104 x 104 five crosses, five noughts under them, then the same
half gone; y 416: a cross and a nought under the pointer, 112 x 112 (x 208) a field's, 22 x 22 (x 432) the panel's;
y 528: 36 x 36 five crosses, five noughts, the two under the pointer; y 564: the first ten half gone.
The file: "MVTICTC1", big-endian u16 520, 600, 0, 0; the pixels, ARGB4444 big-endian."""
import struct
import sys
from PIL import Image


def main():
    im = Image.open(sys.argv[1]).convert('RGBA')
    assert im.size == (520, 600), im.size
    d = im.tobytes()
    px = b''.join(struct.pack('>H', (d[i + 3] >> 4) << 12 | (d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4) for i in range(0, len(d), 4))
    open(sys.argv[2], 'wb').write(b'MVTICTC1' + struct.pack('>4H', 520, 600, 0, 0) + px)


if __name__ == '__main__':
    main()
