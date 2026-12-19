#!/usr/bin/env python3
"""Malvina OS's boot screen as a solid thing -> art/logo3.c. The word: strokes of one width with round ends, each letter =
convex pieces of the face + walls (their edges, those inside the letter left out). The portrait (docs/sketches/ideas/boot-gpt.png): three
layers, the hair, the skin, the bow; a line of a layer = pieces, each a start and runs of one colour.
Usage: mklogo.py out.c     (PIL, numpy; the output is committed)"""
import math, os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + '/../../docs/sketches')
# ---------------------------------------------------------------- the word
SC, W0, X = .95, 6.6, 62
def arc(cx, cy, r, a0, a1, n=12, ry=None):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + (ry or r) * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
A = ([arc(29, X / 2, 27, 0, 360, 16, X / 2 - 4), [(57, X - 3), (57, 3)]], 82)
G = [([[(4, 3), (4, 97), (42, 36), (80, 97), (80, 3)]], 100, 0), A + (0,), ([[(4, 3), (4, 100)]], 22, 0),
     ([[(3, X - 3), (27, 4), (51, X - 3)]], 66, 0), ([[(4, 3), (4, X - 3)], [(4, 88), (4, 89)]], 22, 0),
     ([[(4, 3), (4, X - 3)], [(4, 34)] + arc(28, 34, 23, 180, 0, 8, 25) + [(51, 3)]], 66, 0), (A[0], 98, 0),
     ([arc(45, 50, 43, 0, 360, 20, 47)], 102, 1), ([arc(30, 72, 25, 40, 270, 9, 25) + arc(30, 25, 25, 90, -140, 9, 22)], 62, 1)]
WW = sum(g[1] for g in G)
pts, idx, pieces, walls, letters, x0 = [], {}, [], [], [], 0
def point(p):
    k = (round((p[0] + x0 - WW / 2) * SC), round((p[1] - 50) * SC))
    if k not in idx: idx[k] = len(pts); pts.append(k)
    return idx[k]
for st, w, c in G:
    f0, w0, p0, polys = len(pieces), len(walls), len(pts), []
    def add(q):
        i = []
        for p in q:
            j = point(p)
            if j not in i: i.append(j)
        if len(i) < 3: return
        P = [pts[j] for j in i]
        area = sum(P[k][0] * P[(k + 1) % len(P)][1] - P[(k + 1) % len(P)][0] * P[k][1] for k in range(len(P)))
        if not area: return
        if area > 0: i.reverse(); P.reverse()         # clockwise on the screen (y up here)
        pieces.append(i); polys.append(P)
    for s in st:
        ring = math.dist(s[0], s[-1]) < .01
        nrm = []                                          # the normals of the pieces
        for a, b in zip(s, s[1:]):
            n = math.hypot(b[0] - a[0], b[1] - a[1]); nrm.append((-(b[1] - a[1]) / n, (b[0] - a[0]) / n))
        def joint(k):                                     # a gentle corner: both pieces end in the same two points
            p, q = nrm[(k - 1) % len(nrm)], nrm[k % len(nrm)]
            if not ring and not 0 < k < len(nrm): return None
            d = p[0] * q[0] + p[1] * q[1]
            return ((p[0] + q[0]) / (1 + d), (p[1] + q[1]) / (1 + d)) if d > .6 else None
        for k, (a, b) in enumerate(zip(s, s[1:])):
            u, v = joint(k) or nrm[k], joint(k + 1) or nrm[k]
            add([(a[0] + u[0] * W0, a[1] + u[1] * W0), (b[0] + v[0] * W0, b[1] + v[1] * W0), (b[0] - v[0] * W0, b[1] - v[1] * W0), (a[0] - u[0] * W0, a[1] - u[1] * W0)])
        for k, a in enumerate(s):                         # the ends and the sharp corners
            if not joint(k): add(arc(a[0], a[1], W0, 22.5, 337.5, 7))
    def inside(q, P):
        return all((b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]) < 0 for a, b in zip(P, P[1:] + P[:1]))
    for i, P in zip(pieces[f0:], polys):
        for a, b, A_, B_ in zip(i, i[1:] + i[:1], P, P[1:] + P[:1]):
            dx, dy = B_[0] - A_[0], B_[1] - A_[1]; n = math.hypot(dx, dy)
            out = [(A_[0] + dx * k / 8 - dy / n * .7, A_[1] + dy * k / 8 + dx / n * .7) for k in range(1, 8)]
            if all(any(inside(q, O) for O in polys if O is not P) for q in out): continue
            walls.append((a, b, round(-dy / n * 16384), round(dx / n * 16384)))
    letters.append((round((x0 + w / 2 - WW / 2) * SC), f0, len(pieces), w0, len(walls), c)); x0 += w
assert len(pts) <= 420, len(pts)           # L3_PTS
# ---------------------------------------------------------------- the portrait
N = 230
import o8_boot as O8
a, al = O8.portrait()
h, w = al.shape; nw = int(w * N / h)
im = Image.fromarray(a.astype(np.uint8)).resize((nw, N), Image.LANCZOS)
rgb = np.asarray(im).astype(int)
m = np.asarray(Image.fromarray((al * 255).astype(np.uint8)).resize((nw, N), Image.LANCZOS)) > 128
r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
yy, xx = np.mgrid[0:N, 0:nw]; lum = (r + g + b) / 3
kind = np.full((N, nw), -1)
kind[m & (b - r > 45) & (lum > 100)] = 0
kind[m & (b - r <= 45) & (lum > 150) & (yy >= N * .34)] = 1
kind[m & (b - r <= 60) & (lum > 150) & (yy < N * .34) & ~((yy > N * .27) & (xx > nw * .42) & (xx < nw * .62))] = 2
def spread(v, todo):
    v = v.copy(); todo = todo.copy()
    while todo.any():
        best = np.full(v.shape, -1)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            s = np.roll(v, (dy, dx), (0, 1)); best = np.where((best < 0) & (s >= 0), s, best)
        new = todo & (best >= 0)
        if not new.any(): break
        v[new] = best[new]; todo &= ~new
    return v
def islands(v, least):                                  # small spots of a class join what is around them
    v = v.copy(); seen = np.zeros(v.shape, bool); kill = np.zeros(v.shape, bool)
    for y in range(N):
        for x in range(nw):
            if seen[y, x] or v[y, x] < 0: continue
            st, got = [(y, x)], []; seen[y, x] = True
            while st:
                p = st.pop(); got.append(p)
                for q in ((p[0] + 1, p[1]), (p[0] - 1, p[1]), (p[0], p[1] + 1), (p[0], p[1] - 1)):
                    if 0 <= q[0] < N and 0 <= q[1] < nw and not seen[q] and v[q] == v[y, x]: seen[q] = True; st.append(q)
            if len(got) < least:
                for p in got: kill[p] = True
    v[kill] = -1
    return spread(v, kill)
kind = islands(spread(kind, m & (kind < 0)), 60); kind[~m] = -1
flat = Image.fromarray(np.where(m[..., None], rgb, rgb[m].mean(0).astype(int)).astype(np.uint8)).quantize(22, Image.MEDIANCUT, dither=0)
P = np.array(flat.getpalette()[:66]).reshape(-1, 3)
col = islands(np.where(m, np.asarray(flat).astype(int), -1), 5)
colours = [tuple(int(round(v / 17)) for v in c) for c in P]
BACK = len(colours); colours.append((3, 5, 9))           # the hair behind the face
data, rows, total = [], [], 0
for k in range(3):
    mask = m if k == 0 else kind == k
    c = np.where(kind == k, col, BACK)
    for y in range(N):
        rows.append(len(data)); x = 0
        while x < nw:
            if not mask[y, x]: x += 1; continue
            head = len(data); data += [x, 0]
            while x < nw and mask[y, x]:
                e = x
                while e < nw and mask[y, e] and c[y, e] == c[y, x]: e += 1
                data += [e, int(c[y, x])]; data[head + 1] += 1; x = e
                total += 1
        data.append(255)                                  # no more pieces in this line
assert nw < 255 and len(data) < 65536
with open(sys.argv[1], 'w') as f:
    f.write('/* made by tools/mklogo.py: do not edit */\n#include "solid.h"\n')
    def arr(t, n, d, flat=True):
        f.write('const %s %s[] = {\n' % (t, n))
        for i in range(0, len(d), 24 if flat else 8): f.write(','.join(str(v) if flat else '{%s}' % ','.join(map(str, v)) for v in d[i:i + (24 if flat else 8)]) + ',\n')
        f.write('};\n')
    f.write('const int l3_pts = %d, por_w = %d, por_h = %d;\n' % (len(pts), nw, N))
    arr('pos_t', 'l3_pt', pts, 0); arr('wall_t', 'l3_wall', walls, 0); arr('letter_t', 'l3_letter', letters, 0)
    off, flatp = [0], []
    for p in pieces: flatp += p; off.append(len(flatp))
    arr('uint16_t', 'l3_piece', off); arr('int16_t', 'l3_corner', flatp)
    colours += [(0, 0, 0)] * (28 - len(colours))
    arr('uint8_t', 'por_rgb', sum(map(list, colours), [])); arr('uint16_t', 'por_row', rows); arr('uint8_t', 'por_run', data)
print('word', round(WW * SC), 'points', len(pts), 'pieces', len(pieces), 'walls', len(walls), '| portrait', nw, N, 'runs', total, 'bytes', len(data))
