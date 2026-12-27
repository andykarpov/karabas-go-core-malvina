#!/usr/bin/env python3
"""О67 o67zx: a file of every kind zxpic.c knows, its contents random (the same each time), and drawn ones for the window.

  gen.py all <dir>     the random files; prints "<the reference's type> <name>" a line (moroz1999/zx-image, compared by hand)
  gen.py show <dir>    the drawn ones: a.scr b.bsc c.hrg d.grf e.mg1, f.mg1 (a broken header), notes.txt"""
import os
import random
import struct
import sys

R = random.Random(67)


def rb(n):
    return R.randbytes(n)


def sxg(fmt, w, h, colours):
    pal = b''.join(struct.pack('<H', 0x8000 | R.randrange(32768) if k & 1 else R.randrange(25) << 10 | R.randrange(25) << 5 | R.randrange(25)) for k in range(colours))
    return b'\x7fSXG' + bytes([2, 0, 0, fmt]) + struct.pack('<HHHH', w, h, 2, len(pal)) + pal + rb(w * h // (2 if fmt == 1 else 1))


def mgh(mode, body=None):
    n = {1: 19456, 2: 18688, 4: 15616, 8: 14080}[mode] - 256
    return b'MGH\x01' + bytes([mode, R.randrange(8), R.randrange(8)]) + bytes(249) + (body or rb(n))


def every():
    return [
        ('standard', 'a.scr', rb(6912)), ('monochrome', 'mono.scr', rb(6144)), ('ulaplus', 'ula.scr', rb(6976)), ('timex81', 't81.scr', rb(12288)),
        ('timexhr', 'thr.scr', rb(12289)), ('attributes', 'a.atr', rb(768)), ('gigascreen', 'a.img', rb(13824)), ('lce', 'a.lce', rb(13824)),
        ('mlt', 'a.mlt', rb(12288)), ('mc', 'a.mc', rb(12288)), ('multicolor', 'a.ifl', rb(9216)), ('multicolor4', 'a.mc4', rb(7680)),
        ('bmc4', 'a.bmc4', rb(11904)), ('bsc', 'a.bsc', rb(11136)), ('stellar', 'a.stl', rb(3072)), ('lowresgs', 'a.hlr', rb(1628)),
        ('tricolor', 'a.3', rb(18432)), ('mg1', 'a.mg1', mgh(1)), ('mg2', 'a.mg2', mgh(2)), ('mg4', 'a.mg4', mgh(4)), ('mg8', 'a.mg8', mgh(8)),
        ('sca', 'a.sca', b'SCA\x01' + struct.pack('<HHBHBH', 256, 192, 0, 2, 0, 14) + b'\x05\x05' + rb(6912 * 2)),
        ('sxg', '4.sxg', sxg(1, 320, 200, 16)), ('sxg', '8.sxg', sxg(2, 256, 192, 256)), ('nxi', 'a.nxi', rb(49664)),
        ('sl2', '1.sl2', rb(49152)), ('sl2', '2.sl2', rb(81920)), ('sl2', '3.sl2', rb(81952)),
        ('sam3', 'a.ss3', rb(24617)), ('sam4', 'a.ss4', rb(24617)), ('ssx', '1.ssx', rb(6928)), ('ssx', '2.ssx', rb(12304)),
        ('ssx', '3.ssx', rb(24580)), ('ssx', '4.ssx', rb(24592)),
        ('grf', 'a.grf', struct.pack('<HHBBBBBB', 512, 240, 4, 0, 128, 0, 1, 19) + rb(16) + bytes(102) + rb(30720)),
        ('chr$', '9.ch$', b'chr$' + bytes([32, 24, 9]) + rb(32 * 24 * 9)), ('chr$', '18.ch$', b'chr$' + bytes([20, 10, 18]) + rb(20 * 10 * 18)),
        ('timexhrg', 'a.hrg', rb(24578)),
    ]


def bits(f, w, h):
    return [bytes(sum((0x80 >> i) * bool(f(x + i, y)) for i in range(8)) for x in range(0, w, 8)) for y in range(h)]


def memory(rows):               # the rows as the Spectrum keeps them
    m = bytearray(6144)
    for y, r in enumerate(rows):
        o = (y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2
        m[o:o + 32] = r
    return bytes(m)


def rings(x, y):                # rings and a ramp of dots
    d = (x - 128) ** 2 + (y - 88) ** 2
    return (d >> 9) & 1 if y < 176 else x % 16 < x // 16


def show():
    px, at = memory(bits(rings, 256, 192)), bytes((x + y) % 7 + 1 | (y // 6) << 3 | (x // 8 & 1) << 6 for y in range(24) for x in range(32))
    wide = bits(lambda x, y: rings(x // 2, y), 512, 192)
    hr = memory([r[0::2] for r in wide]) + memory([r[1::2] for r in wide])
    pal = bytes([0, 0x02, 0x10, 0x12, 0x80, 0x82, 0x90, 0x92, 0x49, 0x03, 0x1C, 0x1F, 0xE0, 0xE3, 0xFC, 0xFF])
    pro = bits(lambda x, y: rings(x // 2, y * 4 // 5), 512, 240)
    return [('a.scr', px + at), ('b.bsc', px + at + bytes((k // 24 & 7) | (k & 7) << 3 for k in range(4224))),
            ('c.hrg', hr + b'\x08' + hr + b'\x10'),
            ('d.grf', struct.pack('<HHBBBBBB', 512, 240, 4, 0, 128, 0, 1, 19) + pal + bytes(102)
             + b''.join(bytes([b, (x >> 2 & 7) | (y >> 5 & 7) << 3 | (x & 1) << 6]) for y, r in enumerate(pro) for x, b in enumerate(r))),
            ('e.mg1', mgh(1, px + px + bytes((y // 4 + x) % 7 + 1 for _ in (0, 1) for y in range(192) for x in range(16)) + bytes(0x46 for _ in range(768)))),
            ('f.mg1', b'MGX' + bytes(19453)), ('notes.txt', b'not shown\n')]


if __name__ == '__main__':
    if sys.argv[1] == 'all':
        for t, n, d in every():
            open(os.path.join(sys.argv[2], n), 'wb').write(d)
            print(t, n)
    else:
        for n, d in show():
            open(os.path.join(sys.argv[2], n), 'wb').write(d)
