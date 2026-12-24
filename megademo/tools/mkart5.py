#!/usr/bin/env python3
"""Part 5's letters, neon sign, light and words -> art/part5.c.   mkart5.py text.txt out.c wall.bin [look.png]
The look is the approved sketch's (docs/sketches/o57_shick.py, p5). The wall with the sign and the floor under it: wall.bin for
shick.dat (tools/mkdat.py), 256 colours RGB565 and a byte a pixel; the rain and the ripples are made by the program."""
import math, sys, cairo, numpy as np
from PIL import Image, ImageDraw
S = 4; BW, BH, BASE = 96, 112, 82                            # a letter's box, its base line; DEPTH: how thick the letters are
DEPTH = 11; hexc = lambda h: np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], float)
CHARS = "EATOSR.NILHMFDU#YGCWBPK][" + "'V!:ZJ,?" + 'ŚŃ'
def layer(draw):
    s = cairo.ImageSurface(cairo.FORMAT_A8, BW * S, BH * S); c = cairo.Context(s); c.scale(S, S); c.set_line_join(cairo.LINE_JOIN_ROUND); draw(c); s.flush()
    return (np.ndarray((BH * S, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :BW * S].astype(float) / 255).reshape(BH, S, BW, S).mean((1, 3))
def outline(c, ch):
    if ch == '#':
        for i in range(3):
            x, y, w, h, r = 6 + i * 25, BASE - 66, 22, 66, 5; c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
        return
    c.select_font_face('Lato Black', 0, 1); c.set_font_size(92); e = c.text_extents(ch); q = min(1, 74 / e.width); c.save(); c.translate(43, BASE); c.scale(q, .97); c.move_to(-e.x_bearing - e.width / 2, 0); c.text_path(ch); c.restore()
def glyph(ch):
    def ext(z):
        def d(c): c.translate(z * .8, z); outline(c, ch); c.set_line_width(1.6); c.stroke_preserve(); c.fill()
        return layer(d)
    zs = [ext(z) for z in range(0, DEPTH + 1)]; e = np.max(zs, 0); rim = zs[0]
    def fc(c): outline(c, ch); c.fill_preserve(); c.set_operator(cairo.OPERATOR_CLEAR); c.set_line_width(2.6); c.stroke()
    f = layer(fc); zmap = np.full(e.shape, DEPTH)
    for z in range(DEPTH, -1, -1): zmap[zs[z] > .5] = z
    q = np.zeros(e.shape, int); tone = np.where(zmap <= 4, 4, np.where(zmap <= 8, 13, 14))
    thin = np.round(e * 4).astype(int); q = np.where(thin >= 4, tone, thin)                 # 1..3 its edge, 4 13 14 the side: nearer, farther
    q = np.where((rim > .12) & (thin >= 4), np.where(rim < .3, 5, np.where(rim < .65, 6, 7)), q); q = np.where((rim > .3) & (thin < 4), 15, q)
    q = np.where(rim > .88, 8 + np.round(f * 4).astype(int), q); q[f > .9] = 12               # 8 the rim ... 12 the face
    y = np.nonzero(q.any(1))[0]; x = np.nonzero(q.any(0))[0]; return q[y[0]:y[-1] + 1, x[0]:x[-1] + 1], (int(x[0]), int(y[0]))
def rle(a):                                              # a byte: the run - 1, the index
    o = []
    for row in a:
        i = 0
        while i < len(row):
            j = i
            while j < len(row) and row[j] == row[i] and j - i < 16: j += 1
            o.append((j - i - 1) << 4 | int(row[i])); i = j
    return o
font, box = [], []
for ch in CHARS: q, (x, y) = glyph(ch); box.append((x, y, q.shape[1], q.shape[0], len(font))); font += rle(q)
# ---------------------------------------------------------------- the sign: tubes of 22 in a casing of 30, by the distance from the middle
L = [('ff3ad0', [[(212, 290), (120, 372), (222, 432), (118, 520)]]), ('3aff7a', [[(278, 300), (254, 486)], [(268, 394), (330, 412)], [(326, 310), (342, 524)]]), ('ffe82a', [[(420, 312), (372, 470), (472, 490), (424, 312)]]),
     ('3ad8ff', [[(566, 330), (512, 312), (490, 410), (548, 474)]]), ('ff3ad0', [[(604, 304), (622, 500)], [(668, 336), (616, 410), (690, 444)]])]
FLOOR, FROWS = 552, 56; YY, XX = np.mgrid[0:FLOOR, 0:800].astype(float); X, Y = XX + .5, YY + .5; dist = []; rs = np.random.RandomState(5)
for _, st in L:
    d = np.full(X.shape, 99.)
    for q in st:
        for (x0, y0), (x1, y1) in zip(q, q[1:]):
            t = np.clip(((X - x0) * (x1 - x0) + (Y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2), 0, 1); d = np.minimum(d, np.hypot(X - x0 - t * (x1 - x0), Y - y0 - t * (y1 - y0)))
    dist.append(d)
def blur(a, s, ax):
    n = int(s * 3); k = np.exp(-(np.arange(-n, n + 1) / s) ** 2 / 2); k /= k.sum(); return np.apply_along_axis(lambda v: np.convolve(np.pad(v, n), k, 'valid'), ax, a)
g = lambda a, s: blur(blur(a, s, 0), s, 1)
# ---------------------------------------------------------------- the wall: the light of the night and of the sign on bricks of 50 x 25
top, mid, low = hexc('140822'), hexc('2c0e42'), hexc('170b2a'); v = (Y / 600)[..., None]
light = np.where(v < .5, top + (mid - top) * v * 2, mid + (low - mid) * (v * 2 - 1)) + (np.exp(-((X - 400) ** 2 + ((Y - 400) * 1.5) ** 2) / 260 ** 2) * 46)[..., None] * [1, .35, 1.1]
lit = sum(np.clip(12 - d, 0, 1)[..., None] * hexc(c_) for (c_, _), d in zip(L, dist)); light = light + g(lit, 12) * .34 + g(lit, 34) * .62
row = (YY // 24).astype(int); u = XX + (row % 2) * 24; colm = (u // 48).astype(int); bx, by = u % 48, YY % 24
own = rs.uniform(.80, 1.12, (40, 40))[row, colm]; hue = rs.uniform(-.07, .07, (40, 40, 3))[row, colm]
def noise(s): n = g(rs.normal(0, 1, X.shape), s); return n / n.std()
rough = noise(.8) * .05 + noise(3) * .055 + noise(20) * .05; edge = np.minimum(np.minimum(bx, 47 - bx), np.minimum(by, 23 - by)) + noise(2) * .35
joint = np.clip(1.9 - edge, 0, 1); hi = np.clip(1 - abs(by - 2.4), 0, 1) * .22 + np.clip(1 - abs(bx - 2.4), 0, 1) * .10 - np.clip(1 - abs(by - 21.5), 0, 1) * .22 - np.clip(1 - abs(bx - 45.5), 0, 1) * .12
wall = light * ((own + rough + hi)[..., None] + hue) * (1 - joint * .56)[..., None]; wall *= (1 - .55 * np.clip((Y - 528) / 24, 0, 1) ** 2)[..., None]      # it darkens to the ground
def paint(pic, al, col): return pic * (1 - al[..., None]) + np.asarray(col) * al[..., None]
def lines(P, w):
    s = cairo.ImageSurface(cairo.FORMAT_A8, 800 * 2, FLOOR * 2); c = cairo.Context(s); c.scale(2, 2); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_width(w)
    for q in P: c.move_to(*q[0]); c.curve_to(*q[1], *q[2], *q[3]); c.stroke()
    s.flush(); return (np.ndarray((FLOOR * 2, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :1600].astype(float) / 255).reshape(FLOOR, 2, 800, 2).mean((1, 3))
wire = [((212, 290), (225, 262), (262, 274), (278, 300)), ((326, 310), (345, 276), (395, 282), (420, 312)), ((424, 312), (445, 280), (490, 286), (512, 312)), ((566, 330), (580, 296), (592, 284), (604, 304))]
wall = paint(wall, lines([[(x + 3, y + 5) for x, y in q] for q in wire], 5) * .5, (4, 2, 8)); wall = paint(wall, lines(wire, 4), (20, 14, 30)); wall = paint(wall, lines([[(x - 1, y - 1) for x, y in q] for q in wire], 1.1) * .5, (120, 90, 150))
for (c_, _), d in zip(L, dist):
    sh = np.roll(np.roll(d, 7, 0), 5, 1); wall *= (1 - .35 * np.clip((19 - sh) / 7, 0, 1) * (d > 15))[..., None]                                                # the casing's shadow
for (c_, _), d in zip(L, dist):
    c_ = hexc(c_); wall = paint(wall, np.clip(15.5 - d, 0, 1), (12, 6, 20)); wall = paint(wall, np.clip(1 - abs(d - 13.6), 0, 1) * .5, c_ * .55)
    k = np.clip(d / 11, 0, 1)[..., None]; tube = c_ * (.62 + .38 * np.sqrt(1 - k ** 2)); w = np.exp(-(d / 5.2) ** 2)[..., None]; tube = tube + (255 - tube) * w * .97; wall = wall * (1 - np.clip(11.3 - d, 0, 1)[..., None]) + tube * np.clip(11.3 - d, 0, 1)[..., None]
s = cairo.ImageSurface(cairo.FORMAT_A8, 800 * 2, FLOOR * 2); c = cairo.Context(s); c.scale(2, 2); c.select_font_face('Lato Black', 0, 1); c.set_font_size(18); c.move_to(730, 322); c.show_text('TM'); s.flush()
wall = paint(wall, (np.ndarray((FLOOR * 2, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :1600].astype(float) / 255).reshape(FLOOR, 2, 800, 2).mean((1, 3)), (255, 255, 255))
# ---------------------------------------------------------------- the wet floor: the sign drawn down by the water, a kerb over it
col = lit[270:540].sum(0) / 60; smear, wide = blur(col, 5, 0), blur(col, 26, 0); floor = np.zeros((FROWS, 800, 3)); n2 = g(rs.normal(0, 1, (FROWS, 800)), 1.2); n2 /= n2.std(); n3 = blur(blur(rs.normal(0, 1, (FROWS, 800)), 14, 1), 1.2, 0); n3 /= n3.std()
for r in range(FROWS): k = max(0, 1 - r / 64) * min(1, .25 + r / 12); floor[r] = (hexc('0e0918') + (smear * .55 + wide * .34) * k ** 1.25 * (1 + .16 * n3[r])[:, None]) * (1 + .10 * n2[r])[:, None]
floor[:2] = floor[:2] * .3
pic = np.clip(np.vstack([wall, floor]), 0, 255).astype(np.uint8); im = Image.fromarray(pic)
pal = np.array(im.quantize(256, Image.Quantize.MEDIANCUT, kmeans=4).getpalette()[:768]).reshape(-1, 3); p565 = np.unique((pal[:, 0] >> 3) << 11 | (pal[:, 1] >> 2) << 5 | pal[:, 2] >> 3); p565 = np.concatenate([p565, np.zeros(256 - len(p565), int)])
p888 = np.stack([(p565 >> 11) * 255 // 31, (p565 >> 5 & 63) * 255 // 63, (p565 & 31) * 255 // 31], 1).astype(np.uint8); pi = Image.new('P', (1, 1)); pi.putpalette(p888.reshape(-1).tolist()); q = np.asarray(im.quantize(palette=pi, dither=Image.Dither.FLOYDSTEINBERG))
open(sys.argv[3], 'wb').write(p565.astype('>u2').tobytes() + q.astype(np.uint8).tobytes())
if len(sys.argv) > 4: Image.fromarray(p888[q]).save(sys.argv[4])
# ---------------------------------------------------------------- the way of the sparks along the tubes, 3 pixels a step; the light of a spark 0..7
way = []
for _, st in L:
    for q in st:
        P = []
        for (x0, y0), (x1, y1) in zip(q, q[1:]): n = max(1, round(math.hypot(x1 - x0, y1 - y0) / 3)); P += [(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n) for i in range(n)]
        way += [(round(x), round(y), min(7, i // 2, (len(P) - 1 - i) // 2)) for i, (x, y) in enumerate(P)] + [(0, 0, 0)] * 10
# ---------------------------------------------------------------- the words
t = [l.rstrip('\n') for l in open(sys.argv[1], encoding='utf8') if l[0] != '#'][0]; text = []; i = 0
while i < len(t):
    if t[i] in '^~': text.append((0x80 if t[i] == '^' else 0x90) | int(t[i + 1])); i += 2
    else: text.append(CHARS.index(t[i]) + 1 if t[i] != ' ' else 0); i += 1
places = sum(q < 0x80 for q in text); text.append(255)
def arr(name, ty, v, k=40): return ['const %s %s = {' % (ty, name)] + [','.join(map(str, v[i:i + k])) + ',' for i in range(0, len(v), k)] + ['};']
o = ['/* made by tools/mkart5.py: do not edit */', '#include "part5.h"'] + arr('p5_font[]', 'uint8_t', font) + arr('p5_text[]', 'uint8_t', text)
o += ['const box5_t p5_box[CHARS5] = {', ' '.join('{%d,%d,%d,%d,%d},' % b for b in box), '};', 'const spot5_t p5_way[WAY5] = {', ' '.join('{%d,%d,%d},' % w for w in way), '};']
open(sys.argv[2], 'w').write('\n'.join(o) + '\n')
open(sys.argv[2].replace('part5.c', 'part5_at.h'), 'w').write('/* made by tools/mkart5.py */\n' + ''.join('#define %s %d\n' % q for q in (('CHARS5', len(CHARS)), ('BASE5', BASE), ('WAY5', len(way)), ('FLOOR5', FLOOR), ('FROWS5', FROWS), ('PLACES5', places))))
print('letters', len(font), 'colours', len(set(p565)), 'way', len(way), 'places', places, 'widest', max(b[2] for b in box), 'highest', min(b[1] for b in box), 'lowest', max(b[1] + b[3] for b in box))
