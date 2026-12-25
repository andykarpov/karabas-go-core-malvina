#!/usr/bin/env python3
"""Part 1: the sky with the logo and the planets, the silver letters, the letters of the first line, the Earth that turns.   mkart1.py text out.h dir"""
import sys
from kit import *
from kit import GL
txt, hdr, out = sys.argv[1:4]; L = [l.rstrip('\n') for l in open(txt)]; line = L[1]; rows = [l[:8] for l in L[2:]]; X, Y = grid()
o = '#define ROWS1 %d\n' % len(rows)
# the first line
cs = chars(line); font(out, 'line1', cs, toy(34, 'Lato', 1), 32, 10, 3, 4, soft=1.5); o += carr('text1', line + ' ' * 90, cs)
# silver, full of the evening sky; a bright rim, a black line around
CW, CH = 96, 98; cs = chars(''.join(rows)); pics = {' ': (None, 97, 0)}; r = random.Random(2)
def metal(ch, w, h, fill, edge, x=13, y=13, lw=15, cw=CW, chh=CH, spark=0):
    f, k = surf(cw, chh, 4); k.translate(x, y); k.set_line_join(cairo.LINE_JOIN_MITER); k.set_line_cap(cairo.LINE_CAP_SQUARE); k.set_miter_limit(1.5); squared(k, ch, w, h); q = k.copy_path(); k.set_source_rgb(0, 0, 0); k.set_line_width(lw + 9); k.stroke()
    k.append_path(q); k.set_source_rgb(*hexc(edge)); k.set_line_width(lw + 5); k.stroke(); k.append_path(q); k.set_source(fill); k.set_line_width(lw); k.stroke()
    if spark:
        k.set_operator(cairo.OPERATOR_ATOP)
        for _ in range(spark): k.set_source_rgba(1, 1, 1, r.random()); k.arc(r.uniform(-8, w + 8), r.uniform(-8, h + 8), .6 + r.random(), 0, 7); k.fill()
    return down(img(f), 4)
sil = lin(-8, 78, 'f4fbff', '9fb6d8', '3a4a7a', '0e1338', 'dfe9ff', '7f92c0')
for ch in cs[1:]: pics[ch] = (metal(ch, 70, 72, sil, 'e8f2ff', spark=16), 97, 0)
o += cfont(out, 'silver1', cs, pics, CH); o += 'static const uint8_t rows1[ROWS1][8] = {%s};\n' % ','.join('{%s}' % ','.join(str(cs.index(c)) for c in w) for w in rows)
# the sky
n1, n2 = noise(W, H, 210, 3), noise(W, H, 130, 8); a = np.zeros((H, W, 3)) + [3, 4, 14] + np.clip(n1 - .47, 0, 1)[..., None] * [330, 70, 420] + np.clip(n2 - .5, 0, 1)[..., None] * [20, 210, 330]
f, c = surf(); r = random.Random(5)
for _ in range(520): d = r.random(); c.set_source_rgba(.75 + .25 * r.random(), .85, 1, .25 + .75 * d); c.arc(r.uniform(0, W), r.uniform(0, H), .45 + 1.0 * d ** 3, 0, 7); c.fill()
a = over(a, down(img(f)))
def noise3(p, seed, base, octs=6):       # smooth noise on the ball: no seam
    r = np.random.default_rng(seed); o = 0; k = 1.0; t = 0; F = base
    for _ in range(octs):
        g = r.random((32, 32, 32)); q = p * F + 100; i = np.floor(q).astype(int); f = q - i; f = f * f * (3 - 2 * f); s = 0
        for dx in (0, 1):
            for dy in (0, 1):
                for dz in (0, 1): s = s + g[(i[..., 0] + dx) & 31, (i[..., 1] + dy) & 31, (i[..., 2] + dz) & 31] * np.abs(1 - dx - f[..., 0]) * np.abs(1 - dy - f[..., 1]) * np.abs(1 - dz - f[..., 2])
        o = o + k * s; t += k; k *= .5; F *= 2.03
    return o / t
def ballp(lo, la): return np.stack([np.cos(la) * np.cos(lo), np.sin(la), np.cos(la) * np.sin(lo)], -1)
LIGHT = np.array((-.75, -.35, .56)); LIGHT /= np.linalg.norm(LIGHT)
def sphere(cx, cy, r, S=1):
    u, v = (X - cx) / r, (Y - cy) / r; d2 = u * u + v * v; z = np.sqrt(np.clip(1 - d2, 0, 1)); dif = np.clip(u * LIGHT[0] + v * LIGHT[1] + z * LIGHT[2], 0, 1); return u, v, z, d2, dif, np.clip((1 - np.sqrt(d2)) * r + .5, 0, 1)
def put(a, cx, cy, r, tex, rim=None):
    u, v, z, d2, dif, m = sphere(cx, cy, r)
    if rim: dd = np.sqrt(d2) - 1; a = a + (np.where(dd > 0, .62 * np.exp(-dd * 15), 0) * np.clip(u * LIGHT[0] + v * LIGHT[1] + .55, 0, 1) * (1 - m))[..., None] * np.array(rim)
    q = tex(np.stack([u, v, z], -1)) * (dif[..., None] ** .8 * 1.12 + .02)
    if rim: q = q + np.array(rim) * (((1 - z) ** 3) * (dif + .12))[..., None]
    return a * (1 - m[..., None]) + np.clip(q, 0, 255) * m[..., None]
def moon(p):
    n = noise3(p, 5, 2.2); q = np.array([176, 190, 205]) * (.45 + .9 * n)[..., None]; rr_ = np.random.default_rng(4)
    for _ in range(46):
        d = rr_.normal(size=3); d /= np.linalg.norm(d); s = rr_.uniform(.05, .2); t = np.arccos(np.clip(p @ d, -1, 1)) / s; q = q * (1 - .28 * np.clip(1.2 - t, 0, 1) * (t < .9))[..., None] + (36 * np.exp(-((t - 1) * 6) ** 2))[..., None]
    return q
def red(p): return np.array([215, 74, 42]) * (.5 + 1.0 * noise3(p, 6, 2))[..., None]
def earth(p):
    n = noise3(p, 21, 1.5, 7); cl = noise3(p * [1, 2.2, 1], 9, 1.9, 7); hi = noise3(p, 31, 5, 4); la = np.abs(p[..., 1]); L = np.clip((n - .545) * 26, 0, 1)[..., None]
    sea = np.array([10, 52, 150]) + np.array([8, 70, 60]) * np.clip((n - .42) * 9, 0, 1)[..., None] * (1 - L); dry = np.clip((hi - .45) * 4 + (.45 - la) * 1.2, 0, 1)[..., None]; land = np.array([44, 128, 48]) * (1 - dry) + np.array([196, 160, 92]) * dry
    w = np.clip((cl - .53) * 6.5, 0, 1)[..., None]; ice = np.clip((la + (hi - .5) * .3 - .83) * 14, 0, 1)[..., None]; q = sea * (1 - L) + land * L; q = q * (1 - w * .9) + 248 * w * .9; return q * (1 - ice) + 244 * ice
a = put(a, 612, 418, 50, moon); a = put(a, 148, 524, 21, red); EX, EY, ER = 700, 497, 100; tilt = -.4
def turn(p): c_, s_ = math.cos(tilt), math.sin(tilt); return np.stack([p[..., 0] * c_ + p[..., 1] * s_, -p[..., 0] * s_ + p[..., 1] * c_, p[..., 2]], -1)
a = put(a, EX, EY, ER, lambda p: earth(turn(p)), rim=(90, 170, 255))
gold = lambda: lin(-8, 80, 'fff6c0', 'ffc832', 'a85a08', '4a1c02', 'ffe27a', 'c8780c'); grn = lin(-8, 80, 'e8ffd8', '58e84a', '0c7a2a', '033a14', '9cff7a', '149a38'); lay = np.zeros((H, W, 4))
def word(t, x, y, gap, fl, ed):
    for ch in t:
        g = metal(ch, 74, 72, fl, ed, cw=102); h_, w_ = g.shape[:2]; xx, yy = x - 13, y - 13; q = lay[yy:min(H, yy + h_), xx:xx + w_]; q[:] = over(q, g[:q.shape[0]]); x += 74 + gap
word('THE', 18, 316, 24, gold(), 'fff0b0'); word('LYRA', 18, 414, 24, gold(), 'fff0b0'); word('II', 378, 512, 2, grn, 'd0ffc0'); a = over(a, glow(lay, 11, .45), lay)
save(out, 'sky1', rgb565(a)); view(a, out + '/../sky1.png')
# the Earth: 256 colours round the ball, 512 x 128, each row twice; for each point where to look and how much light (32 steps, dithered) -> a table of RGB565
lo, la = np.meshgrid((np.arange(512) + .5) / 512 * 2 * math.pi, ((np.arange(128) + .5) / 128 - .5) * math.pi); t = earth(ballp(lo, la)); ix, pal = clut(t, 256); save(out, 'globe1', np.concatenate([ix, ix], 1))
lut = np.zeros((32, 256, 3)); lv = (np.arange(32) / 31); lut[:] = pal[None] * (lv ** 1)[:, None, None] * 1.14
u, v, z, d2, dif, m = sphere(EX, EY, ER); B = bayer(H, W); spans, wh, sh = [], [], []
for y in range(EY - ER, EY + ER):
    x = np.nonzero(d2[y] < (1 - 1.6 / ER) ** 2)[0]; x = x[x < W]
    if not len(x) or y >= H: continue
    x0, n = int(x[0]), len(x) & ~1; p = turn(np.stack([u[y, x0:x0 + n], v[y, x0:x0 + n], z[y, x0:x0 + n]], -1)); lo = (np.arctan2(p[:, 2], p[:, 0]) / 2 / math.pi * 512) % 512; la = np.clip((np.arcsin(np.clip(p[:, 1], -1, 1)) / math.pi + .5) * 128, 0, 127.99)
    dd = ((np.arange(x0, x0 + n) * 3 + y * 5) % 8 / 8 - .44) * .5; wh.append((np.clip(la + dd, 0, 127.99).astype('>u4') << 10) + (lo.astype('>u4') & 511)); l = np.clip(dif[y, x0:x0 + n] ** .8 * 31 + B[y, x0:x0 + n], 0, 31.99).astype(int); sh.append((l << 8).astype('>u2')); spans += [x0, y, n]
save(out, 'where1', np.concatenate(wh).astype('>u4')); save(out, 'light1', np.concatenate(sh)); rimc = np.array((90, 170, 255)); l5 = lut + rimc * 0; g = np.clip(l5, 0, 255); save(out, 'lut1', ((g[..., 0] * 31 / 255 + .5).astype(int) << 11 | (g[..., 1] * 63 / 255 + .5).astype(int) << 5 | (g[..., 2] * 31 / 255 + .5).astype(int)).astype('>u2'))
o += '#define SPANS1 %d\n#define DOTS1 %d\nstatic const int16_t span1[SPANS1][3] = {%s};\n' % (len(spans) // 3, sum(len(q) for q in wh), ','.join('{%d,%d,%d}' % tuple(spans[i:i + 3]) for i in range(0, len(spans), 3)))
# a star that flashes: 8 sizes
g = np.zeros((8 * 32, 32, 4))
for i in range(8):
    f, c = surf(32, 32, 4); q = (i + 1) / 8; star4(c, 16, 16, 15 * q, 1); c.arc(16, 16, 1.2 + 1.6 * q, 0, 7); c.set_source_rgb(1, 1, 1); c.fill(); s = down(img(f), 4); e = glow(s, 2.2, 1.2); e[..., :3] = [150, 200, 255]; g[i * 32:i * 32 + 32] = over(e, s)
save(out, 'flash', argb(g)); header(hdr, o)
