"""О49: apps/bbs/bbfont.h from u_vga16.bdf (MIT, Dmitry Bolkhovityanov; the Debian package console-setup, Fonts/bdf): the
   characters of CP437, CP866, KOI8-R, Latin-1, the box drawing and a few more, 8 x 16, and the three code pages.
   mkbbfont.py <u_vga16.bdf> > bbfont.h"""
import re
import sys

LOW = '\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼'
g = {}
for m in re.finditer(r'ENCODING (\d+)\n.*?BBX (\d+) (\d+) (-?\d+) (-?\d+)\nBITMAP\n(.*?)ENDCHAR', open(sys.argv[1], encoding='latin-1').read(), re.S):
    n, w, h, x, y = (int(v) for v in m.groups()[:5])
    rows = [int(v, 16) >> x for v in m[6].split()]
    top = 12 - (y + h)                                  # the ascent 12, the descent 4
    a = [0] * 16
    for k, v in enumerate(rows):
        if 0 <= top + k < 16:
            a[top + k] = v & 0xFF
    g[n] = a
cps = []
for e in ('cp437', 'cp866', 'koi8-r'):
    t = [ord(c) for c in bytes(range(256)).decode(e)]
    if e != 'koi8-r':
        t[1:32] = [ord(c) for c in LOW[1:]]
        t[127] = 0x2302
    cps.append([0x20 if n < 32 or n == 0xA0 else n for n in t])
want = set(range(0x20, 0x7F)) | set(range(0xA1, 0x100)) | set(range(0x2500, 0x25A1)) | {0xFFFD}
want |= {ord(c) for c in 'ЄІЇҐєіїґЎў№€–—‘’“”„…•™←→↑↓'}
for t in cps:
    want |= set(t)
codes = sorted(n for n in want if n in g)
ix = {n: k for k, n in enumerate(codes)}
lost = sorted(n for t in cps for n in t if n not in ix)
if lost:
    sys.exit('not in the font: ' + ' '.join('%04X' % n for n in lost))
print('''/* apps/bbs/mkbbfont.py from u_vga16.bdf:
 * Copyright (c) 2000, 2001 by Dmitry Bolkhovityanov. All Rights Reserved.
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions: the above copyright notice and this permission notice
 * shall be included in all copies or substantial portions of the Software.
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
 * WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE XFREE86 PROJECT
 * BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT
 * OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */''')
print('#define BB_GLYPHS %d' % len(codes))
print('static const uint16_t BB_CODE[BB_GLYPHS] = {        /* the Unicode of each, in order */')
for k in range(0, len(codes), 16):
    print('\t' + ' '.join('0x%04X,' % n for n in codes[k:k + 16]))
print('};\nconst uint8_t bb_font[BB_GLYPHS][16] = {')
for n in codes:
    print('\t{ %s },' % ', '.join('0x%02X' % v for v in g[n]))
print('};\nstatic const uint16_t BB_CP[3][256] = {             /* CP437, CP866, KOI8-R: a byte -> its glyph */')
for t in cps:
    print('\t{')
    for k in range(0, 256, 16):
        print('\t\t' + ' '.join('%3d,' % ix[n] for n in t[k:k + 16]))
    print('\t},')
print('};')
