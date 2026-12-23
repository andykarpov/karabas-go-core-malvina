"""О53: apps/bbs/ripfont.h, the letters of RIPscrip's text: the ten stroked fonts from the Hershey fonts (.jhf of the package
   hershey-fonts-data) and the 8 x 8 one from font8x8 (Daniel Hepper, public domain). The shapes are theirs; the width of each
   letter and the height of a line are numbers, as RIPterm 1.54 has them, so that a text fits where a BBS wants it.
   The signs font8x8 lacks: u_vga16.bdf's (see mkbbfont.py), two rows into one.
   mkripfont.py <dir of *.jhf> <dir of font8x8_*.h> <u_vga16.bdf> <6x10.pcf.gz> > ripfont.h
   6x10: the X11 font "-Misc-Fixed-*--10-*" (public domain): Small, whose capitals are 7 dots high, has to be drawn for the dots."""
import gzip
import io
import os
import re
import sys

import numpy as np
from PIL import PcfFontFile

# name, Hershey's file, above the base line, below it, the height of a capital, steps of a coordinate in a unit; the widths of ASCII 32 .. 126
FONTS = [
    ('triplex', 'rowmant', 24, 7, 21, 1,
     '16 7 14 18 17 21 22 7 11 10 13 21 21 21 9 21 21 21 21 21 21 21 21 21 21 21 7 7 20 21 20 16 24 19 20 18 20 19 18 20 22 10 14 20 16 24 22 19 20 19 20 17 18 22 19 23 19 21 17 7 14 8 19 17 6 17 19 16 18 16 12 17 21 10 12 20 10 32 21 17 19 17 15 14 15 21 17 23 18 18 15 10 4 9 14'),
    ('small', '6x10', 7, 2, 6, 1,
     '6 3 5 6 6 7 6 4 5 5 6 6 6 6 4 6 6 6 6 6 6 6 6 6 6 6 5 5 6 6 5 6 6 6 6 6 6 6 6 6 6 5 6 6 6 6 6 6 6 6 6 6 6 6 6 6 6 6 6 5 6 5 6 6 6 6 6 6 6 6 5 6 6 5 6 6 5 6 6 6 6 6 6 6 5 6 6 6 6 6 6 6 3 6 6'),
    ('sans', 'futuram', 25, 7, 21, 1,
     '16 8 16 20 18 23 24 7 13 13 15 22 22 22 10 24 22 22 22 22 22 22 22 22 22 22 8 8 21 22 21 18 26 21 18 20 19 17 17 20 19 6 15 19 17 21 19 21 18 21 18 19 18 19 21 27 19 20 19 12 24 12 18 22 7 18 18 17 18 17 13 18 17 8 8 17 6 28 17 18 18 18 15 16 12 17 17 23 17 17 17 10 5 10 23'),
    ('gothic', 'gothiceng', 25, 7, 21, 1,
     '16 9 14 18 17 21 23 8 11 10 13 21 21 21 8 21 21 21 21 21 21 21 21 21 21 21 8 8 20 21 20 15 24 26 22 21 21 20 22 22 22 19 18 22 20 27 23 23 20 23 22 21 21 22 21 25 21 21 18 7 17 8 19 20 7 14 16 12 15 12 12 16 16 8 8 15 8 24 16 16 16 16 12 14 9 16 15 23 17 16 15 11 6 9 20'),
    ('script', 'scriptc', 25, 12, 21, 1,
     '21 9 13 18 19 21 24 5 12 15 12 22 22 22 9 24 22 22 22 22 22 22 22 22 22 22 9 10 20 22 20 15 24 20 20 17 24 17 19 23 23 16 14 23 19 31 22 18 22 22 22 20 25 22 21 26 26 21 19 7 19 8 19 17 5 16 14 11 16 10 13 15 15 7 15 14 8 25 18 14 15 15 13 11 9 15 15 21 16 15 14 10 4 9 17'),
    ('simplex', 'rowmans', 28, 7, 21, 1,
     '12 6 14 18 17 21 22 6 10 11 13 22 22 22 9 14 22 22 22 22 22 22 22 22 22 22 6 6 20 22 20 15 24 19 17 19 17 15 14 18 18 4 14 17 13 20 18 19 17 19 17 17 15 18 17 22 17 17 17 7 14 8 19 17 6 16 15 15 16 15 10 16 15 7 9 13 4 26 15 16 15 16 9 14 10 15 14 19 14 15 14 10 4 9 14'),
    ('triplex script', 'timesib', 24, 7, 21, 1,
     '16 10 16 17 19 20 24 6 15 15 12 19 19 19 5 29 19 19 19 19 19 19 19 19 19 19 8 9 18 19 18 15 23 20 23 19 22 23 23 19 28 16 20 27 19 30 27 18 24 18 23 21 20 23 20 24 26 22 22 9 29 9 15 20 6 20 14 14 20 14 21 19 21 13 16 19 9 35 24 16 22 17 18 15 12 24 18 28 21 21 16 7 2 7 20'),
    ('complex', 'timesr', 28, 7, 21, 1,
     '18 7 15 20 19 23 24 7 12 12 15 23 23 23 8 25 23 23 23 23 23 23 23 23 23 23 7 7 21 23 21 17 26 23 22 20 22 21 21 23 25 12 16 24 20 26 24 21 22 21 23 19 20 25 23 27 23 24 19 12 27 12 21 23 7 20 21 18 21 18 14 19 23 12 11 22 12 34 23 19 21 21 18 16 16 23 21 27 21 21 17 10 5 10 23'),
    ('european', 'futural', 45, 10, 42, 2,
     '29 8 15 27 35 54 40 10 15 15 25 32 32 32 9 19 32 32 32 32 32 32 32 32 32 32 8 12 28 28 28 30 31 37 32 34 35 30 29 35 33 6 27 32 27 42 34 36 32 39 31 32 31 33 35 53 35 35 33 14 19 14 24 32 22 26 27 26 27 27 21 27 26 6 11 24 6 40 26 27 27 27 23 26 26 26 28 37 27 26 25 14 7 14 31'),
    ('bold', 'futural', 53, 7, 40, 2,
     '21 14 14 31 27 40 32 10 17 17 24 33 33 33 13 40 33 33 33 33 32 33 33 32 33 33 13 19 25 29 25 26 26 36 32 34 33 31 28 33 30 15 28 34 29 38 32 33 30 33 30 31 33 32 34 58 31 35 33 22 26 22 29 29 10 28 30 29 30 29 18 29 30 14 18 30 14 40 27 29 30 30 21 27 18 27 29 40 31 28 27 20 13 19 29'),
]


def jhf(path):
    """ASCII 32 .. in turn: the strokes, y up from the base line"""
    s, out, at = open(path).read().replace('\n', ''), [], 0
    while at + 8 <= len(s):
        n = int(s[at + 5:at + 8])
        v = [s[at + 8 + 2 * k:at + 10 + 2 * k] for k in range(n)]
        at += 8 + 2 * n
        st = [[]]
        for p in v[1:]:
            if p == ' R':
                st.append([])
            else:
                st[-1].append((ord(p[0]) - 82, 9 - (ord(p[1]) - 82)))
        out.append([q for q in st if q])
    return out


def outline(strokes, r):
    """the line around strokes drawn with a round pen of the radius r, as closed strokes (Bold: hollow letters)"""
    Z = 6                                               # dots in a unit
    p = [q for s in strokes for q in s]
    x0, y0 = min(q[0] for q in p) - r - 1, min(q[1] for q in p) - r - 1
    w, h = int((max(q[0] for q in p) + r + 1 - x0) * Z) + 2, int((max(q[1] for q in p) + r + 1 - y0) * Z) + 2
    X, Y = np.meshgrid(x0 + np.arange(w) / Z, y0 + np.arange(h) / Z)
    d = np.full((h, w), 1e9)
    for s in strokes:
        for (ax, ay), (bx, by) in zip(s, s[1:] or s):
            ux, uy = bx - ax, by - ay
            t = np.clip(((X - ax) * ux + (Y - ay) * uy) / ((ux * ux + uy * uy) or 1), 0, 1)
            d = np.minimum(d, np.hypot(X - ax - t * ux, Y - ay - t * uy))
    m = d <= r
    go = {}                                             # the edges between in and out, the inside on the left
    for y, x in zip(*np.nonzero(m)):
        for o, a, b in (((y - 1, x), (x, y), (x + 1, y)), ((y, x + 1), (x + 1, y), (x + 1, y + 1)), ((y + 1, x), (x + 1, y + 1), (x, y + 1)), ((y, x - 1), (x, y + 1), (x, y))):
            if not m[o]:
                go.setdefault(a, []).append(b)

    def thin(q):                                        # Douglas-Peucker
        if len(q) < 3:
            return q
        (ax, ay), (bx, by) = q[0], q[-1]
        n = ((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5
        e = [abs((x - ax) * (by - ay) - (y - ay) * (bx - ax)) / n if n else ((x - ax) ** 2 + (y - ay) ** 2) ** 0.5 for x, y in q]
        k = max(range(len(q)), key=e.__getitem__)
        return thin(q[:k + 1])[:-1] + thin(q[k:]) if e[k] > 0.4 * Z else [q[0], q[-1]]
    out = []
    while go:
        a = min(go)
        ring = [a]
        while True:
            b = go[ring[-1]].pop()
            if not go[ring[-1]]:
                del go[ring[-1]]
            ring.append(b)
            if b == a:
                break
        k = len(ring) // 2
        out.append([(x0 + (x - 0.5) / Z, y0 + (y - 0.5) / Z) for x, y in thin(ring[:k + 1])[:-1] + thin(ring[k:])])
    return out


def dots(path):
    """ASCII 32 .. in turn: the strokes through a bitmap font's dots, a unit a dot, y up from the base line"""
    f, out = PcfFontFile.PcfFontFile(io.BytesIO(gzip.open(path).read())), []
    for c in range(32, 127):
        _, (dx0, dy0, _, _), _, im = f.glyph[c]
        p = {(x + dx0, -(y + dy0) - 1) for y in range(im.height) for x in range(im.width) if im.getpixel((x, y))}
        s, used = [], set()
        for ux, uy in ((1, 0), (0, 1), (1, 1), (1, -1)):
            for x, y in sorted(p):
                def go(x, y):                           # from this dot to the next one this way; a slant only where no straight way is
                    return (x + ux, y + uy) in p and (not ux or not uy or ((x + ux, y) not in p and (x, y + uy) not in p))
                if go(x, y) and not ((x - ux, y - uy) in p and go(x - ux, y - uy)):
                    a = (x, y)
                    while go(x, y):
                        used.add((x, y))
                        x, y = x + ux, y + uy
                    used.add((x, y))
                    s.append([a, (x, y)])
        out.append(s + [[q, q] for q in sorted(p - used)])
    return out


BLOB = [[(0, 0), (1, 0), (1, 1), (0, 1), (0, 0)]]
SMALL = {                                               # drawn here: signs of the 6x10 that do not look well enlarged
    '.': BLOB, ',': BLOB + [[(1, 0), (0, -2)]], ':': BLOB + [[(x, y + 3) for x, y in BLOB[0]]], ';': BLOB + [[(1, 0), (0, -2)], [(x, y + 3) for x, y in BLOB[0]]],
    'M': [[(0, 0), (0, 6), (2, 3), (4, 6), (4, 0)]], '0': [[(1, 0), (0, 1), (0, 5), (1, 6), (3, 6), (4, 5), (4, 1), (3, 0), (1, 0)]],
}


def bits():
    """a code point -> its 8 rows, the left dot the highest bit"""
    g = {}
    for f in ('basic', 'ext_latin', 'greek', 'box', 'block'):
        t = open(os.path.join(sys.argv[2], 'font8x8_%s.h' % f)).read()
        base = {'basic': 0, 'ext_latin': 0xA0, 'greek': 0x390, 'box': 0x2500, 'block': 0x2580}[f]
        for k, m in enumerate(re.finditer(r'\{((?:\s*0x[0-9A-Fa-f]{2}\s*,?){8})\s*\}', t)):
            g[base + k] = [int('{:08b}'.format(int(v, 16))[::-1], 2) for v in re.findall('0x[0-9A-Fa-f]{2}', m[1])]
    for m in re.finditer(r'ENCODING (\d+)\n.*?BBX (\d+) (\d+) (-?\d+) (-?\d+)\nBITMAP\n(.*?)ENDCHAR', open(sys.argv[3], encoding='latin-1').read(), re.S):
        n, w, h, x, y = (int(v) for v in m.groups()[:5])
        a = [0] * 32
        for k, v in enumerate(m[6].split()):
            a[12 - (y + h) + k] = int(v, 16) >> x & 0xFF
        g.setdefault(n, [a[k] | a[k + 1] for k in range(0, 16, 2)])
    return g


out = ['''/* apps/bbs/mkripfont.py:
 * - the strokes: the Hershey Fonts, originally created by Dr. A. V. Hershey while working at the U. S. National Bureau of Standards;
 *   the format of the font data was originally created by James Hurt, Cognition, Inc., 900 Technology Park Drive, Billerica, MA 01821.
 *   Changed: placed and scaled to the widths of RIPscrip's fonts.
 * - the 8 x 8 letters: font8x8 by Daniel Hepper, after Marcel Sondaar and IBM's VGA fonts, public domain; the signs it lacks: the VGA font
 *   by Dmitry Bolkhovityanov, its licence in bbfont.h.
 * - Small: the X11 font Misc-Fixed 6x10, public domain. */''',
       'struct rip_font {', '\tuint8_t up, down, unit;          /* above, below the base line; steps of a coordinate in a unit */',
       '\tuint8_t width[95];              /* ASCII 32 .. 126, units */', '\tuint16_t at[96];                /* its strokes: at[k] .. at[k + 1] */',
       '\tconst int8_t *strokes;          /* x, y pairs; -128 alone: the pen goes up */', '};']
heads = []
for k, (name, f, up, down, cap, unit, widths) in enumerate(FONTS):
    g, ws, at, st = [SMALL.get(chr(c + 32), s) for c, s in enumerate(dots(sys.argv[4]))] if name == 'small' else jhf(os.path.join(sys.argv[1], f + '.jhf')), [int(v) for v in widths.split()], [0], []
    assert len(ws) == 95 and len(g) >= 95
    pen = 2.6 if name == 'bold' else 0                  # its letters are hollow
    for c in range(95):
        s, w, ky = g[c], ws[c], (cap - 2 * pen) / 21
        if s:
            xs = [p[0] for q in s for p in q]
            lo, ink, room = min(xs), max(xs) - min(xs), w - 2 * cap / 21 - 2 * pen
            kx = min(ky, max(room, 1) / ink) if ink else ky
            off = max(0, (room - ink * kx) / 2) + pen
            if unit == 1:                               # as big as Hershey (or the bitmap) has them: every point on a dot
                ky, room = 1, w - 1 - (name != 'small')
                kx = min(1, max(room, 1) / ink) if ink else 1
                off = max(0, int(room - ink * kx) // 2)
                if chr(c + 32) in ',.':
                    off = min(off, 1)
            kd = min(ky, (down - pen) / 7) if name in ('european', 'bold') else ky
            s = [[((x - lo) * kx + off, (y * ky if y > 0 else y * kd) + pen) for x, y in q] for q in s]
            for n, q in enumerate(outline(s, pen) if pen else s):
                if n:
                    st.append(-128)
                for x, y in q:
                    p = [round(x * unit), round(y * unit)]
                    assert all(-128 < v < 128 for v in p), (name, chr(c + 32), p)
                    st += p
        at.append(len(st))
    out.append('static const int8_t RF%d[] = {         /* %s: %s */' % (k + 1, name, f))
    out += ['\t' + ' '.join('%d,' % v for v in st[i:i + 32]) for i in range(0, len(st), 32)] + ['};']
    heads.append('\t{ %d, %d, %d,\n\t  { %s },\n\t  { %s },\n\t  RF%d },' % (up, down, unit, ', '.join(map(str, ws)), ', '.join(map(str, at)), k + 1))
out += ['static const struct rip_font rip_fonts[10] = {'] + heads + ['};']
g, low = bits(), '\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼'
cp = [ord(c) for c in bytes(range(256)).decode('cp437')]
cp[1:32] = [ord(c) for c in low[1:]]
cp[127] = 0x2302
none = sorted(c for c in cp if c not in g)
print('ripfont: no picture for ' + ' '.join(map(chr, none)), file=sys.stderr)
out += ['static const uint8_t rip_8x8[256][8] = {        /* CP437 */'] + ['\t{ %s },' % ', '.join('0x%02X' % v for v in g.get(c, [0] * 8)) for c in cp] + ['};']
print('\n'.join(out))
