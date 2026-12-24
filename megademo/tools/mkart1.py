#!/usr/bin/env python3
"""Part 1's pictures -> art/part1.c. The logo is a panorama 1600x208 of "levels", coloured by the program (the waves run):
0 nothing, 1-15 white coming in, 16-31 white to navy, 32-47 navy to the fill, 48-63 the shadow. Letters are 4 bits a pixel:
0 nothing, 1-7 the outline coming in, 8-15 the outline to the fill.   mkart1.py text.txt out.c [look.png]
Needs cairo, numpy, PIL and the fonts Lato Black, DejaVu Sans Bold; the output is committed."""
import math, sys, cairo, numpy as np
from PIL import Image, ImageFilter
W, H, S = 1600, 208, 4
def cover(draw, w=W, h=H):
    s = cairo.ImageSurface(cairo.FORMAT_A8, w * S, h * S); c = cairo.Context(s); c.scale(S, S)
    c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND); draw(c); s.flush()
    a = np.ndarray((h * S, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :w * S].astype(float) / 255
    return a.reshape(h, S, w, S).mean((1, 3))
def text(c, t, x, y, size, rot=0, slant=0, sx=1, font='Lato Black'):
    c.save(); c.select_font_face(font, 0, 1); c.set_font_size(size); e = c.text_extents(t); c.translate(x, y); c.rotate(rot)
    c.transform(cairo.Matrix(sx, 0, slant, 1, 0, 0)); c.move_to(-e.x_bearing - e.width / 2, 0); c.text_path(t); c.restore()
def star(c, x, y, r):
    c.new_sub_path(); c.move_to(x, y - r)
    for k in range(1, 9): q = r if k % 2 == 0 else r * .16; c.line_to(x + q * math.sin(k * math.pi / 4), y - q * math.cos(k * math.pi / 4))
    c.close_path()
def note(c, x, y, r):
    c.new_sub_path(); c.arc(x, y, r, 0, 7); c.new_sub_path(); c.rectangle(x + r * .55, y - r * 4, r * .45, r * 4); c.new_sub_path(); c.arc(x + r * 3.2, y - r * .5, r, 0, 7)
    c.new_sub_path(); c.rectangle(x + r * 3.75, y - r * 4.4, r * .45, r * 4); c.move_to(x + r * .55, y - r * 4); c.line_to(x + r * 4.2, y - r * 4.5); c.line_to(x + r * 4.2, y - r * 3.4); c.line_to(x + r * .55, y - r * 2.9); c.close_path()
def big(c):
    for t, x, r in zip('SHICK', (556, 672, 764, 862, 986), (-.12, .08, 0, -.05, .1)): text(c, t, x, 156 + 9 * math.sin((x - 413) / 60), 176, r)
def mid(c):                                              # KAZ and Ziutek
    text(c, 'KAZ', 196, 136, 132, -.06, -.22); text(c, 'Ziutek', 1392, 132, 118, -.07, -.22)
def small(c):
    text(c, 'MEGADEMO', 902, 200, 36); text(c, 'CODED BY', 128, 32, 30, -.06); text(c, 'MUSIC BY', 1270, 32, 30, -.06)
    text(c, 'of', 226, 188, 34, -.06, -.2); text(c, 'ESI', 306, 190, 62, -.06, -.2, 1.35); text(c, 'of', 1434, 190, 34, -.06, -.2); text(c, 'ESI', 1514, 192, 62, -.06, -.2, 1.35)
def bits(c):
    for x, y, r in ((62, 170, 11), (352, 40, 13), (28, 60, 9), (415, 150, 8), (470, 34, 14), (1088, 26, 16), (1070, 180, 11), (620, 196, 9), (700, 18, 10), (1130, 110, 8), (1560, 30, 11), (1190, 176, 10), (520, 190, 8)): star(c, x, y, r)
    for x, y, r in ((1180, 96, 6), (1252, 186, 5), (1420, 26, 5)): note(c, x, y, r)
    c.fill()
def layer(shape, white, navy):
    def st(w):
        def f(c):
            shape(c); c.set_line_width(w) if w else None
            c.stroke_preserve() if w else None; c.fill()
        return cover(f)
    return st(white), st(navy), st(0)
L = np.zeros((H, W)); bigfill = np.zeros((H, W), bool)
A = [layer(big, 17, 11), layer(mid, 13, 8), layer(small, 9, 6)]
sh = np.clip(sum(a[0] for a in A), 0, 1); im = Image.fromarray((np.pad(sh, ((5, 0), (3, 0)))[:H, :W] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(5)); sh = np.asarray(im) / 255 * .8
L = np.where(sh > .04, 48 + np.round(np.clip(sh, 0, 1) * 15), 0)
b = cover(bits); L = np.where(b > .08, np.maximum(1, np.round(b * 15)), L)
for w, n, f in A:
    L = np.where(w > .06, np.where((L >= 48) & (w < .3), L, np.maximum(1, np.round(w * 15))), L); L = np.where(n > .05, 16 + np.round(n * 15), L); L = np.where(f > .04, 32 + np.round(f * 15), L)
L = L.astype(np.uint8)
def rle(row):                                            # pairs: how many, the level
    o = []; i = 0
    while i < len(row):
        j = i
        while j < len(row) and row[j] == row[i] and j - i < 255: j += 1
        o += [j - i, int(row[i])]; i = j
    return o
# ---------------------------------------------------------------- the letters
SIZE, GH, BASE, PAD = 43, 48, 35, 4
lines = [l.rstrip('\n') for l in open(sys.argv[1]) if l[:1] in 'YC']
chars = sorted(set(''.join(l[2:] for l in lines).replace('{logo}', '').replace('{music}', '').replace('{fly}', '')) - {' '})
font = []
for ch in chars:
    m = {}
    def g(c, w):
        c.select_font_face('DejaVu Sans', 0, 1); c.set_font_size(SIZE); m['a'] = c.text_extents(ch).x_advance; c.move_to(PAD, BASE); c.text_path(ch)
        if w: c.set_line_width(w); c.stroke_preserve()
        c.fill()
    w = 64; o = cover(lambda c: g(c, 7), w, GH); f = cover(lambda c: g(c, 0), w, GH); adv = round(m['a']); w = (adv + 2 * PAD + 1) & ~1
    v = np.where(o > .07, np.maximum(1, np.round(o * 7)), 0); v = np.where(f > .05, 8 + np.round(f * 7), v)[:, :w].astype(int)
    font.append((ord(ch), adv, w, v))
def cols(s):                                             # letters with the column of the original's 8-pixel cells
    out, ev, c = [], {}, 0; i = 0
    while i < len(s):
        if s[i] == '{': j = s.index('}', i); ev[s[i + 1:j]] = c; i = j + 1; continue
        if s[i] != ' ': out.append((c, chars.index(s[i])))
        c += 1; i += 1
    return out, ev, c
CELL, LOOP = 29, 1036
y, ev, _ = cols(lines[0][2:]); c, _, _ = cols(lines[1][2:]); m = ev['music']; first = next(k for k, g in y if k > m)
intro = [k for k in y if k[0] < m + 30]; loop = [(k - m, g) for k, g in y if k >= m]; low = [(k + first - m, g) for k, g in c]
def place(t):                                            # a phrase begins at its cell and is spread evenly to its last one
    ph = []; o = []; x = 0
    for k, g in t:
        if not ph or k > ph[-1][-1][0] + 3: ph.append([])
        ph[-1].append((k, g))
    for p in ph:
        n = p[-1][0] - p[0][0]; gaps = sum(b[0] - a[0] - 1 for a, b in zip(p, p[1:])); nat = sum(font[g][1] for _, g in p[:-1])
        x = max(p[0][0] * CELL, x + 40 if o else 0); more = n * CELL - nat - 15 * gaps
        sp = min(1.5, max(-.6, more / max(1, n))); wide = 15 + min(8, max(0, (more - sp * n) / max(1, gaps)))
        for (k, g), nx in zip(p, p[1:] + [None]):
            o.append((round(x), g)); x += font[g][1] + sp
            if nx: x += (nx[0] - k - 1) * wide
    return o
out = ['/* made by tools/mkart1.py: do not edit */', '#include "part1.h"']
def arr(t, n, v, k=24): out.append('const %s %s[%d] = {' % (t, n, len(v))); out.extend(','.join(map(str, v[i:i + k])) + ',' for i in range(0, len(v), k)); out.append('};')
data, at = [], []
for r in L: at.append(len(data)); data += rle(r)
arr('uint32_t', 'p1_row', at); arr('uint8_t', 'p1_logo', data, 40)
gd, go = [], []
for _, a, w, v in font: go.append(len(gd)); gd += [int(r[i]) << 4 | int(r[i + 1]) for r in v for i in range(0, w, 2)]
arr('uint32_t', 'p1_gofs', go); arr('uint8_t', 'p1_gadv', [f[1] for f in font]); arr('uint8_t', 'p1_gw', [f[2] for f in font]); arr('uint8_t', 'p1_glyph', gd, 40)
gl = []                                                  # the glints: 8 sizes, 32x32, 4 bits of alpha
for k in range(8):
    r = 2 + 13 * (k + 1) / 8; q = np.round(np.clip(cover(lambda c: (star(c, 16, 16, r), c.fill(), c.arc(16, 16, r * .2, 0, 7), c.fill()), 32, 32), 0, 1) * 15).astype(int); gl += [int(a[i]) << 4 | int(a[i + 1]) for a in q for i in range(0, 32, 2)]
arr('uint8_t', 'p1_glint', gl, 40)
ends = {}
for n, t in (('intro', intro), ('loop', loop), ('low', low)):
    p = place(t); ends[n] = p[-1][0]; out.append('const letter_t p1_%s[%d] = {' % (n, len(p) + 1)); out.extend(' '.join('{%d,%d},' % q for q in p[i:i + 12]) for i in range(0, len(p), 12)); out.append('{0xFFFF,0} };')
arr('int16_t', 'sin1k', [round(16384 * math.sin(i * math.pi / 512)) for i in range(1024)])
out[1:2] = ['#include "part1.h"', '/* music %d logo %d fly %d */' % (m, ev['logo'], ev['fly'])]
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
open(sys.argv[2].replace('part1.c', 'part1_at.h'), 'w').write('/* made by tools/mkart1.py: pixels of the line where things happen */\n#define AT_LOGO %d\n#define AT_MUSIC %d\n#define AT_FLY %d\n#define LOOP_PX %d\n' % (ev['logo'] * CELL, m * CELL, (ev['fly'] - m) * CELL, LOOP * CELL))
print('logo %d bytes, letters %d of %d bytes, events' % (len(data), len(font), len(gd)), ev, 'ends', ends, 'loop', LOOP * CELL)
if len(sys.argv) > 3:
    C = np.zeros((H, W, 3)) + [40, 20, 90]; k = L.astype(int); wh, nv, fl = np.array([255., 255, 255]), np.array([42., 10, 90]), np.array([255., 150, 60])
    f = ((k & 15) / 15)[..., None]; g = k >> 4
    for q, z in ((0, C * (1 - f) + wh * f), (1, wh * (1 - f) + nv * f), (2, nv * (1 - f) + fl * f), (3, C * (1 - f))): C = np.where((g == q)[..., None], z, C)
    Image.fromarray(C.astype(np.uint8)).save(sys.argv[3])
