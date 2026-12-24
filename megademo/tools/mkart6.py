#!/usr/bin/env python3
"""Part 6 (docs/PLAN.md, О57.7): the marble boards by lines and the long line of words.
mkart6.py text/part6.txt art/part6.c build/floor6.bin build/line6.bin [look.png]

floor6.bin: for each of the 240 lines of a plane, from the horizon to the eye (d), for each of its N phases of the way ahead one period
of the board (2 tiles, d + D0 pixels), 16 shades, 4 bits a pixel; a line before HALF6 is there twice: the second half a pixel aside.
line6.bin: the words by columns of TH rows, runs: high 4 bits length - 1, low 4 bits the colour."""
import sys, math
import numpy as np, cairo
D, D0, K, NMAX, HALF6, TH, CELL, PAIR = 240, 6, 220., 80, 80, 48, 28.95, 1024
P = [d + D0 for d in range(D)]; N = [min(NMAX, max(8, math.ceil(p * p / K))) for p in P]
# ---- the board: s 0..1 is dark marble, 2..3 light marble, between them the edge of two tiles
v, u = np.mgrid[0:PAIR, 0:PAIR] / PAIR
def noise(seed, top):                                    # smooth and periodic
    r = np.random.RandomState(seed); a = np.zeros((PAIR, PAIR))
    for i in range(-top, top + 1):
        for j in range(-top, top + 1):
            q = math.hypot(i, j)
            if 0 < q <= top: a += np.cos(2 * np.pi * (i * u + j * v + r.rand())) * r.randn() / q ** 1.1
    return a / a.std()
tile = (np.floor(u * 2) + 2 * np.floor(v * 2)).astype(int); light = (tile == 0) | (tile == 3)
a, b = noise(3, 3), noise(8, 6); turn = np.array([0, 1.9, 3.7, 5.2])[tile]
vein = np.abs(np.sin(2 * np.pi * (u + v) + 2.1 * a + .5 * b + turn))
cloud = .5 + .5 * np.sin(1.3 * a + 2 * np.pi * v + turn)
silk = (.5 + .5 * np.cos(2 * np.pi * (u - v) + 2.2 * a + turn)) ** 2                  # broad folds, and a thin vein here and there
dark = np.clip(.04 + .16 * cloud + .62 * silk + .42 * np.exp(-vein * 6), 0, 1); lite = np.clip(1 - (.12 * cloud + .62 * silk + .34 * np.exp(-vein * 6)), 0, 1)
s = np.where(light, 2 + lite, dark)
def level(x): return np.where(x < 1, x * 6, np.where(x < 2, 6 + (x - 1) * 3, 9 + (x - 2) * 6))      # 0..15
I = np.zeros((2 * PAIR + 1, PAIR)); I[1:] = np.cumsum(np.concatenate([s, s]), 0)                    # sums along the way
def cum(tab, x):                                         # the sum up to x (in cells, any), over the first axis of a doubled table
    n = PAIR; k = np.floor(x / n); r = x - k * n; i = np.floor(r).astype(int); f = (r - i)[:, None]
    return k[:, None] * tab[n] + tab[i] * (1 - f) + tab[i + 1] * f
BAY = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16. + 1 / 32
rows, out = {}, bytearray()
def lines(d, half):
    p, n = P[d], N[d]; c = K / (d + D0); near, far = K / (d + D0 + .5), K / (d + D0 - .5); f = np.arange(n) / n
    if far - near < 1.5 / n: m = (far + near) / 2; near, far = m - .75 / n, m + .75 / n               # near the eye a phase is wider than a line: softer edges
    q = (cum(I, (far + f) * PAIR) - cum(I, (near + f) * PAIR)) / ((far - near) * PAIR)                  # n x PAIR
    J = np.zeros((2 * PAIR + 1, n)); J[1:] = np.cumsum(np.concatenate([q, q], 1).T, 0)
    x = (np.arange(p) + .5 * half) * PAIR / p; w = PAIR / p
    r = ((cum(J, x + w) - cum(J, x)) / w).T                                                             # n x p
    lv = level(r); t = BAY[(np.arange(n)[:, None] + d) % 4, np.arange(p)[None] % 4]
    return np.clip(np.floor(lv + t), 0, 15).astype(np.uint8)
for d in range(D):
    for half in range(2 if d < HALF6 else 1):
        r = lines(d, half); rows[d, half] = r
        if P[d] & 1: r = np.concatenate([r, r[:, :1]], 1)                                               # a whole number of bytes
        out += (r[:, 0::2] << 4 | r[:, 1::2]).astype(np.uint8).tobytes()
open(sys.argv[3], 'wb').write(out)
# ---- the words
text = open(sys.argv[1]).read().rstrip('\n').replace('\n', '')
def shape(c, sx, sy, base, gap):
    x = 0
    for ch in text:
        c.save(); c.translate(x, base); c.scale(sx, 1); c.move_to(0, 0); c.text_path(ch); c.restore(); x += (c.text_extents(ch).x_advance * sx) + gap
    return x
def ctx(w):
    f = cairo.ImageSurface(cairo.FORMAT_A8, w, TH); c = cairo.Context(f); c.select_font_face('Lato', 0, 1); c.set_font_size(37); return f, c
f, c = ctx(8); SX = 1.34; raw = shape(c, SX, 1, 0, 0); want = len(text) * CELL; gap = (want - raw) / len(text); BASE = 36
def ink(x0, w, stroke):
    f, c = ctx(w); c.translate(-x0, 0); shape(c, SX, 1, BASE, gap)
    if stroke: c.set_line_width(stroke); c.set_line_join(cairo.LINE_JOIN_ROUND); c.stroke_preserve()
    c.fill(); return np.frombuffer(f.get_data(), np.uint8).reshape(TH, f.get_stride())[:, :w] / 255.
W = int(round(want)) // 4 * 4; face, rim = np.zeros((TH, W)), np.zeros((TH, W))
for x0 in range(0, W, 8192): w = min(8192, W - x0); face[:, x0:x0 + w] = ink(x0, w, 0); rim[:, x0:x0 + w] = ink(x0, w, 7)
halo = rim.copy(); k = np.exp(-np.arange(-6, 7) ** 2 / 14.); k /= k.sum()
for ax in (0, 1): halo = np.apply_along_axis(lambda z: np.convolve(z, k, 'same'), ax, halo)
al = np.maximum(rim, np.clip(halo * .62, 0, .6))
q = np.where(face > .06, 6 + np.round(face * 9), np.round(al * 6)).astype(np.uint8)                      # 1..6 the rim, 7..15 the rim to the face
run = bytearray()
for x in range(W):
    col = q[:, x]; i = 0
    while i < TH:
        j = i
        while j < TH and col[j] == col[i] and j - i < 16: j += 1
        run.append((j - i - 1) << 4 | int(col[i])); i = j
open(sys.argv[4], 'wb').write(run)
with open(sys.argv[2], 'w') as o:
    o.write('/* made by tools/mkart6.py: do not edit */\n#include "part6.h"\nconst uint8_t p6_many[%d] = {%s};\n' % (D, ','.join(map(str, N))))
with open(sys.argv[2].replace('.c', '_at.h'), 'w') as o:
    o.write('/* made by tools/mkart6.py: do not edit */\n#define ROWS6 %d\n#define D06 %d\n#define HALF6 %d\n#define NMAX6 %d\n#define TH6 %d\n#define LINE6 %d\n#define FLOOR6_LEN %du\n#define LINE6_LEN %du\n' % (D, D0, HALF6, NMAX, TH, W, len(out), len(run)))
mem = sum((800 + p + 3) // 2 * 2 * n * (4 if d < HALF6 else 2) for d, (p, n) in enumerate(zip(P, N)))
print('boards %d bytes, %d lines, video memory %.1f MB; words %d letters, %d pixels, gap %.1f, %d bytes' % (len(out), sum(N), mem / 2 ** 20, len(text), W, gap, len(run)))
if len(sys.argv) > 5:
    from PIL import Image
    hx = lambda z: np.array([int(z[i:i + 2], 16) for i in (0, 2, 4)], float)
    path = [hx(z) for z in ('1b1140', '5030a4', 'c4cdea', 'ffffff')]
    def shade(k): x = k / 6 if k < 6 else 1 + (k - 6) / 3 if k < 9 else 2 + (k - 9) / 6; i = min(2, int(x)); return path[i] + (path[i + 1] - path[i]) * (x - i)
    SH = np.array([shade(k) for k in range(16)]); im = np.zeros((600, 800, 3)); F, A = .33, .1
    for d in range(D):
        h = 0; r = rows[d, h][int(F * N[d]) % N[d]]; x = (np.arange(800) - 400 + int(A * P[d])) % P[d]; fog = min(1, 1.12 * math.exp(-d / 22.))
        for y, fc in ((239 - d, hx('5abeff')), (360 + d, hx('ff78be'))): im[y] = SH[r[x]] * (1 - fog) + fc * fog
    st = [hx(z) for z in ('5abeff', '2a2f8a', '160a3a', '6a1f7a', 'ff78be')]
    for y in range(120): z = y / 119 * 4; i = min(3, int(z)); im[240 + y] = st[i] + (st[i + 1] - st[i]) * (z - i)
    x0 = 300; t = q[:, x0:x0 + 800].astype(int); g = [hx(z) for z in ('ffffff', 'fff07a', 'ffa03a')]; rimc = hx('0a0326')
    for y in range(TH):
        z = np.clip((y - 9) / 27, 0, 1) * 2; i = min(1, int(z)); fc = g[i] + (g[i + 1] - g[i]) * (z - i)
        for yy, k in ((276 + y, 1.), (360 + 36 + TH - 1 - y, .4), (240 - 36 - 1 - y, .4)):
            m = t[y][:, None]; colr = np.where(m > 6, rimc + (fc - rimc) * (m - 6) / 9, rimc); aa = np.minimum(1, m / 6) * k; im[yy] = im[yy] * (1 - aa) + colr * aa
    Image.fromarray(im.clip(0, 255).astype(np.uint8)).save(sys.argv[5])
