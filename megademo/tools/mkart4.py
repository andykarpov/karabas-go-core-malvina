#!/usr/bin/env python3
"""Part 4's frame of vines and grass, letters and petals -> art/part4.c.   mkart4.py text.txt out.c [look.png]
The frame is the approved sketch's (docs/sketches/o57_shick.py, p4): one picture of 255 colours in four pieces; the program
makes the pictures of the wind of it."""
import math, random, sys, cairo, numpy as np
from PIL import Image, ImageFilter
W, H, S = 800, 600, 3; TH, SW, GH, M = 88, 88, 104, 8        # the strip above, the sides, the grass; M: the room for the wind
hexc = lambda h: tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))
def surf(): s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W * S, H * S); c = cairo.Context(s); c.scale(S, S); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND); return s, c
def down(s):                                             # premultiplied B G R A, 0..1
    s.flush(); return (np.ndarray((H * S, W * S, 4), np.uint8, bytes(s.get_data())).astype(float) / 255).reshape(H, S, W, S, 4).mean((1, 3))
def over(a, b): return b + a * (1 - b[..., 3:])
r = random.Random(12)
for _ in range(60 * 6): r.random()
v, g = surf()
def path(c, t, x, y, size, sx=1.):
    c.save(); c.select_font_face('Lato Black', 0, 1); c.set_font_size(size); e = c.text_extents(t); c.translate(x, y); c.scale(sx, 1); c.move_to(-e.x_bearing - e.width / 2, 0); c.text_path(t); c.restore()
def leaf(x, y, an, l, col):
    g.save(); g.translate(x, y); g.rotate(an); g.move_to(0, 0); g.curve_to(l * .3, -l * .42, l * .8, -l * .3, l, 0); g.curve_to(l * .8, l * .3, l * .3, l * .42, 0, 0); g.set_source_rgb(*hexc(col)); g.fill(); g.move_to(0, 0); g.line_to(l * .85, 0); g.set_source_rgba(.85, 1, .6, .55); g.set_line_width(1); g.stroke(); g.restore()
def vine(f, n, w):
    P = [f(i / n) for i in range(n + 1)]
    for col, lw in [('0c2a12', w + 3), ('2f7a2a', w), ('8fd05a', w * .3)]: g.move_to(*P[0]); [g.line_to(*p) for p in P[1:]]; g.set_source_rgb(*hexc(col)); g.set_line_width(lw); g.stroke()
    for i in range(2, n, 3):
        x, y = P[i]; an = math.atan2(P[i][1] - P[i - 1][1], P[i][0] - P[i - 1][0]) + r.choice([-1, 1]) * r.uniform(.6, 1.3); leaf(x, y, an, r.uniform(17, 27), r.choice(['1f6a28', '2f9a34', '5cc048', '3fae5a']))
for side in (30, 770):
    for ph in (0, 2.1, 4.2): vine(lambda u, p=ph, sd=side: (sd + 20 * math.sin(u * 15 + p) + 6 * math.sin(u * 41 + p), 610 - 610 * u), 74, 6)
for ph in (0, 2.1, 4.2): vine(lambda u, p=ph: (800 * u, 24 + 14 * math.sin(u * 20 + p) + 4 * math.sin(u * 53 + p)), 96, 6)
for x, y, col in [(38, 150, 'ff4a7a'), (760, 105, 'ffd23a'), (775, 300, 'ff5ad8'), (28, 390, 'ffe05a'), (752, 430, 'ff3a4a'), (190, 26, 'ff4a4a'), (640, 28, 'e05aff'), (90, 34, 'ffc83a')]:
    for z in range(6): g.set_source_rgb(*hexc(col)); g.arc(x + 9 * math.cos(z * 1.047), y + 9 * math.sin(z * 1.047), 7, 0, 7); g.fill()
    q = cairo.RadialGradient(x - 2, y - 2, .3, x, y, 5); q.add_color_stop_rgb(0, 1, 1, 1); q.add_color_stop_rgb(.4, 1, .94, .63); q.add_color_stop_rgb(1, .5, .4, .2); g.set_source(q); g.arc(x, y, 5, 0, 7); g.fill()
path(g, 'ESI', 400, 66, 66, 1.5); q = g.copy_path(); g.set_source_rgb(*hexc('0c2a12')); g.set_line_width(14); g.stroke(); g.append_path(q); l = cairo.LinearGradient(0, 18, 0, 66)
for i, col in enumerate(('fbffd0', 'a8e84a', '2f8a2a')): l.add_color_stop_rgb(i / 2, *hexc(col))
g.set_source(l); g.fill(); vines = down(v)
sh = np.asarray(Image.fromarray((vines[..., 3] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(4))).astype(float) / 255 * .55; shade = np.zeros((H, W, 4)); shade[..., 3] = sh; vines = over(shade, vines)
v, g = surf()
for i in range(420):
    x = r.uniform(-5, 805); h = r.uniform(26, 78); l = r.uniform(-14, 14); z = i / 420; g.move_to(x - 4, 602); g.curve_to(x - 3, 600 - h * .5, x + l * .4, 600 - h * .8, x + l, 600 - h); g.curve_to(x + l * .5 + 3, 600 - h * .7, x + 5, 600 - h * .4, x + 5, 602); g.set_source_rgb(.06 + .16 * z + .08 * r.random(), .22 + .4 * z + .12 * r.random(), .1 + .1 * z); g.fill()
grass = down(v)
# the pieces: above; left; right; below, where the grass is over the vines (the vines stand still there, the grass moves)
alls = over(vines, grass)
A4 = np.round(alls[..., 3] * 15).astype(int); rgb = np.where(alls[..., 3:] > .02, alls[..., 2::-1] / np.maximum(alls[..., 3:], .02), 0); C4 = np.clip(np.round(rgb * 15), 0, 15).astype(int)
word = np.where(A4 > 0, A4 << 12 | C4[..., 0] << 8 | C4[..., 1] << 4 | C4[..., 2], 0)
u, n = np.unique(word, return_counts=True); keep = u[np.argsort(-n * np.where(u == 0, 9, 1))][:255]; print('frame colours', len(u))
ch = lambda q: np.stack([(q >> 12) * 2, q >> 8 & 15, q >> 4 & 15, q & 15], -1).astype(float); near = ((ch(u)[:, None] - ch(keep)[None]) ** 2).sum(-1).argmin(1); pic = near[np.searchsorted(u, word)]
def rle(a):
    o = []
    for row in a:
        i = 0
        while i < len(row):
            j = i
            while j < len(row) and row[j] == row[i] and j - i < 255: j += 1
            o += [j - i, int(row[i])]; i = j
    return o
data = rle(pic[:TH]) + rle(pic[TH:H - GH, :SW]) + rle(pic[TH:H - GH, W - SW:]) + rle(pic[H - GH:])
# ---------------------------------------------------------------- the letters: 6 sizes for the columns, one for the line; 0 nothing, 1..7 the outline, 8..15 the letter
t = [l.rstrip('\n')[:-1] for l in open(sys.argv[1]) if l[0] in 'LC']; line = t[0][2:]; cols = [q[2:] for q in t[1:]]; chars = sorted(set(''.join(t)) - {' '}); LS = [16, 18, 20, 22, 24, 26]; BOX, LINEBOX = 32, 36
def glyph(c_, size, box, wide):
    out = []
    for k in (1, 0):
        s = cairo.ImageSurface(cairo.FORMAT_A8, box * S, box * S); c = cairo.Context(s); c.scale(S, S); c.set_line_join(cairo.LINE_JOIN_ROUND); c.select_font_face('Lato Black', 0, 1); c.set_font_size(size); e = c.text_extents(c_); cap = c.text_extents('H').height
        c.translate(box / 2, box / 2 + cap / 2); q = min(1, wide / e.width); c.scale(q, 1); c.move_to(-e.x_bearing - e.width / 2, 0); c.text_path(c_)
        if k: c.set_line_width(size / 26 * 5); c.stroke_preserve()
        c.fill(); s.flush(); out.append((np.ndarray((box * S, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :box * S].astype(float) / 255).reshape(box, S, box, S).mean((1, 3)))
    o, f = out; q = np.where(o > .07, np.maximum(1, np.round(o * 7)), 0); q = np.where(f > .05, 8 + np.round(f * 7), q).astype(int)
    y = np.nonzero(q.any(1))[0]; x = np.nonzero(q.any(0))[0]; return q, (int(x[0]), int(y[0]), int(x[-1] - x[0] + 1), int(y[-1] - y[0] + 1))
pack = lambda q: (q[:, ::2] << 4 | q[:, 1::2]).reshape(-1).tolist()
font = []; box = []
for s in LS:
    for c_ in chars: q, b = glyph(c_, s, BOX, 24); font += pack(q); box.append(b)
big = []
for c_ in chars: q, b = glyph(c_, 32, LINEBOX, 25); big += pack(q)
# ---------------------------------------------------------------- the petals: 8 turns of one that flutters
petal = []
for k in range(8):
    s = cairo.ImageSurface(cairo.FORMAT_A8, 12 * 8, 12 * 8); c = cairo.Context(s); c.scale(8, 8); c.translate(6, 6); c.rotate(k * math.pi / 8 + .3); c.scale(1, .35 + .65 * abs(math.cos(k * math.pi / 8))); c.move_to(-5, 0); c.curve_to(-2, -5, 4, -4, 5, 0); c.curve_to(4, 4, -2, 5, -5, 0); c.fill(); s.flush()
    petal += np.round((np.ndarray((96, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :96].astype(float) / 255).reshape(12, 8, 12, 8).mean((1, 3)) * 15).astype(int).reshape(-1).tolist()
code = lambda s: [chars.index(q) + 1 if q != ' ' else 0 for q in s]
def arr(name, ty, v, k=40): return ['const %s %s = {' % (ty, name)] + [','.join(map(str, v[i:i + k])) + ',' for i in range(0, len(v), k)] + ['};']
o = ['/* made by tools/mkart4.py: do not edit */', '#include "part4.h"'] + arr('p4_ink[256]', 'uint16_t', [int(q) for q in keep]) + arr('p4_frame[]', 'uint8_t', data) + arr('p4_font[]', 'uint8_t', font) + arr('p4_big[]', 'uint8_t', big) + arr('p4_petal[]', 'uint8_t', petal) + arr('p4_line[]', 'uint8_t', code(line))
o += ['const uint8_t p4_box[SIZES4][CHARS4][4] = {'] + ['{' + ','.join('{%d,%d,%d,%d}' % b for b in box[i * len(chars):(i + 1) * len(chars)]) + '},' for i in range(len(LS))] + ['};', 'const uint8_t p4_col[6][PLACES] = {'] + ['{' + ','.join(map(str, code(c))) + '},' for c in cols] + ['};']
open(sys.argv[2], 'w').write('\n'.join(o) + '\n')
open(sys.argv[2].replace('part4.c', 'part4_at.h'), 'w').write('/* made by tools/mkart4.py */\n' + ''.join('#define %s %d\n' % q for q in (('TH', TH), ('SW', SW), ('GH4', GH), ('SIZES4', len(LS)), ('CHARS4', len(chars)), ('PLACES', len(cols[0])), ('LINE4', len(line)), ('BOX4', BOX), ('BIG4', LINEBOX))))
print('frame', len(data), 'letters', len(font) + len(big), 'chars', len(chars), 'line', len(line), 'columns', [len(c) for c in cols])
if len(sys.argv) > 3:
    w = keep[pic]; a = (w >> 12)[..., None] / 15; c = np.stack([w >> 8 & 15, w >> 4 & 15, w & 15], -1) * 17.; Image.fromarray((c * a + np.array([90, 60, 120]) * (1 - a)).astype(np.uint8)).save(sys.argv[3])
