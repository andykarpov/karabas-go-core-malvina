#!/usr/bin/env python3
"""Д3 sketch d3-logo.png for approval: Malvina OS's boot screen as a solid thing over the demo's floor.
    A: the word of the boot screen, solid     B: the portrait as a relief of cut-out layers     C: both
Drawn as the demo would: no smoothing, 4 bits a channel. The floor is a frame of the demo (argument 1).
    python3 docs/sketches/d3_logo.py floor.png  ->  docs/sketches/d3-logo.png"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o8_boot as O8
BG = Image.open(sys.argv[1]).convert('RGB')
F, HY, DOWN = 600, 235, 215
q4 = lambda c: tuple(int(round(max(0, min(255, v)) / 17)) * 17 for v in c)
def mul(c, k): return tuple(v * k for v in c)
def proj(x, y, z): d = F + z; return 400 + x * F / d, HY - y * F / d
def floorp(x, y, z):
    h = y + DOWN; d = F + z + h * .25; return 400 + (x + h * .25) * F / d, HY + DOWN * F / d

# ------------------------------------------------ the word: strokes of one width with round ends (the idea's letters)
def arc(cx, cy, r, a0, a1, n=12, ry=None):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + (ry or r) * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
X = 62                                                  # the small letters' height
def a_(x): return [arc(x + 29, X / 2, 27, 0, 360, 20, X / 2 - 4), [(x + 57, X - 3), (x + 57, 3)]], 66
def letters():
    out, x = [], 0
    def put(s, w, c): nonlocal x; out.append(([[(px + x, py) for px, py in p] for p in s], c)); x += w
    put([[(4, 3), (4, 97), (42, 36), (80, 97), (80, 3)]], 100, 0)
    s, w = a_(0); put(s, w + 16, 0)
    put([[(4, 3), (4, 100)]], 22, 0)
    put([[(3, X - 3), (27, 4), (51, X - 3)]], 66, 0)
    put([[(4, 3), (4, X - 3)], [(4, 88), (4, 89)]], 22, 0)
    put([[(4, 3), (4, X - 3)], [(4, 34)] + arc(28, 34, 23, 180, 0, 10, 25) + [(51, 3)]], 66, 0)
    s, w = a_(0); put(s, w + 32, 0)
    put([arc(45, 50, 43, 0, 360, 28, 47)], 102, 1)
    put([arc(30, 72, 25, 40, 270, 12, 25) [0:] + arc(30, 25, 25, 90, -140, 12, 22)], 62, 1)
    return out, x
WORD, WW = letters()
def word(im, yaw, pitch, dy, scale):
    d = ImageDraw.Draw(im, 'RGBA'); sh = Image.new('L', im.size, 0); sd = ImageDraw.Draw(sh)
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    def at(p, z, pr):
        x, y = (p[0] - WW / 2) * scale, (p[1] - 50) * scale
        y, z = y * cp - z * sp, y * sp + z * cp
        x, z = x * cy + z * sy, -x * sy + z * cy
        return pr(x, y + dy, z)
    W0 = 6.6
    def stroke(dr, p, z, pr, col):
        for a, b in zip(p, p[1:]):
            n = math.hypot(b[0] - a[0], b[1] - a[1]) or 1; nx, ny = -(b[1] - a[1]) / n * W0 / 1, (b[0] - a[0]) / n * W0
            dr.polygon([at(q, z, pr) for q in ((a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny))], fill=col)
        for a in p: dr.polygon([at(q, z, pr) for q in arc(a[0], a[1], W0, 0, 330, 11)], fill=col)
    order = sorted(WORD, key=lambda l: -(-(l[0][0][0][0] - WW / 2) * sy))
    for st, c in order:
        for z in (-14, 0, 14):
            for p in st: stroke(sd, p, z * scale, floorp, 110)
    im.paste((0, 0, 17), (0, 0), sh)
    for st, c in order:
        face, sidec = ((236, 240, 248), (84, 120, 210)) if c == 0 else ((110, 160, 240), (70, 60, 170))
        near = -1 if cp * cy > 0 else 1
        for i in range(0, 29):
            z = (14 - i) * scale * -near if False else (14 - i) * scale
            k = .55 + .45 * i / 28
            for p in st: stroke(d, p, z, proj, q4(mul(sidec, k)) if i < 28 else q4(face))

# ------------------------------------------------ the portrait: layers with their depths
def load(n):
    global N, nw, m, rgb, kind, quant
    N = n
    a, al = O8.portrait()
    h, w = al.shape; nw = int(w * N / h)
    rgb = np.asarray(Image.fromarray(a.astype(np.uint8)).resize((nw, N), Image.LANCZOS)).astype(int)
    m = np.asarray(Image.fromarray((al * 255).astype(np.uint8)).resize((nw, N), Image.LANCZOS)) > 128
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    yy, xx = np.mgrid[0:N, 0:nw]
    lum = (r + g + b) / 3
    kind = np.full((N, nw), -1)
    kind[m & (b - r > 45) & (lum > 100)] = 0                  # hair and dress
    kind[m & (b - r <= 45) & (lum > 150) & (yy >= N * .34)] = 1   # skin
    kind[m & (b - r <= 60) & (lum > 150) & (yy < N * .34) & ~((yy > N * .27) & (xx > nw * .42) & (xx < nw * .62))] = 2   # the bow
    todo = m & (kind < 0)                                     # the dark lines belong to what is around them
    while todo.any():
        best = np.full(kind.shape, -1)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            s = np.roll(kind, (dy, dx), (0, 1)); best = np.where((best < 0) & (s >= 0), s, best)
        new = todo & (best >= 0)
        if not new.any(): break
        kind[new] = best[new]; todo &= ~new
    quant = (rgb / 34).round() * 34
DEPTH = {0: 0, 1: -18, 2: -34}
def runs(im, mask, colour, put):
    d = ImageDraw.Draw(im)
    for y in range(N):
        x = 0
        while x < nw:
            if not mask[y, x]: x += 1; continue
            c = colour(y, x); e = x
            while e < nw and mask[y, e] and colour(y, e) == c: e += 1
            p = put(x, y), put(e, y)
            lo, hi = sorted((p[0][0], p[1][0]))
            if hi - lo >= .5: d.rectangle([round(lo), p[0][1], max(round(lo), round(hi) - 1), p[0][1]], fill=c)
            x = e
def portrait(im, yaw, dy):
    c, s = math.cos(yaw), math.sin(yaw)
    put = lambda z: (lambda x, y: (round(400 + (x - nw / 2) * c + z * s), HY - dy - N // 2 + y))
    sh = Image.new('L', im.size, 0); sd = ImageDraw.Draw(sh)
    ys, xs = np.nonzero(m)
    for y, x in zip(ys, xs):
        X3 = (x - nw / 2); p = floorp(X3 * c, dy + N / 2 - y, -X3 * s); sd.rectangle([p[0], p[1], p[0] + 1, p[1]], fill=110)
    im.paste((0, 0, 17), (0, 0), sh)
    col = lambda y, x: tuple(int(min(255, v)) for v in quant[y, x])
    for k in (0, 1, 2):
        mask = m if k == 0 else kind == k
        for z in range(DEPTH[k] + 12, DEPTH[k], -1): runs(im, mask, lambda y, x: (34, 51, 119) if k == 0 else (136, 119, 170) if k == 1 else (136, 136, 187), put(z))
        runs(im, mask if k else (kind == 0), col, put(DEPTH[k]))
        if k == 0: runs(im, m & (kind != 0), lambda y, x: (51, 85, 153), put(DEPTH[k]))

def cell(kind_, yaw):
    im = BG.copy()
    if kind_ == 'A': word(im, yaw * .8, .06, 15, 1.02)
    if kind_ == 'B': load(330); portrait(im, yaw, 32)
    if kind_ == 'C': load(230); portrait(im, yaw, 85); word(im, yaw * .6, .03, -84, .95)
    return im
sheet = Image.new('RGB', (1830, 1480), (24, 24, 28)); d = ImageDraw.Draw(sheet)
f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 22)
T = {'A': 'A: надпись с заставки, объёмная', 'B': 'B: портрет — рельеф из слоёв (волосы, лицо, бант), поворачивается', 'C': 'C: портрет и надпись вместе'}
for j, k in enumerate('ABC'):
    d.text((10, 8 + j * 490), T[k], font=f, fill=(230, 230, 230))
    for i, yaw in enumerate((-.75, 0.0, .6)):
        sheet.paste(cell(k, yaw).resize((600, 450), Image.LANCZOS), (5 + i * 608, 38 + j * 490))
        if i == 2 or (k == 'C' and i == 0): cell(k, yaw).save(os.environ.get('OUT', '/tmp') + '/logo_%s%d.png' % (k, i))
sheet.save(HERE + '/d3-logo.png')
