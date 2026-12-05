#!/usr/bin/env python3
"""damaged font files for o4font, from a good one:  badfonts.py <good.mvf> <out dir>
  BadFont-13: cut in the middle of the atlas; -14: a glyph outside the atlas; -15: not a font file;
  -16: two code points out of order"""
import os
import struct
import sys
good, out = open(sys.argv[1], 'rb').read(), sys.argv[2]
n = struct.unpack('>H', good[24:26])[0]
G = 64
open(os.path.join(out, 'BadFont-13.mvf'), 'wb').write(good[:G + 20 * n + (len(good) - G - 20 * n) // 2])
b = bytearray(good)
struct.pack_into('>H', b, G + 20 * 40 + 14, 2000)          # glyph 40: ax far right
open(os.path.join(out, 'BadFont-14.mvf'), 'wb').write(b)
open(os.path.join(out, 'BadFont-15.mvf'), 'wb').write(b'This is not a font file.\n' * 10)
b = bytearray(good)
b[G + 20 * 50:G + 20 * 52] = good[G + 20 * 51:G + 20 * 52] + good[G + 20 * 50:G + 20 * 51]
open(os.path.join(out, 'BadFont-16.mvf'), 'wb').write(b)
