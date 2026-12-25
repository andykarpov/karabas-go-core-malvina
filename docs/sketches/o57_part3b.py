#!/usr/bin/env python3
"""О57, part 3 livelier: a moving sketch (not the program): flying stars and a sky that changes, balls that answer the drums, a floor
that mirrors, a band that changes its shape with the music.   o57_part3b.py OUTDIR first last step   (frames of 1/30 s) """
import sys, math, cairo, numpy as np
from PIL import Image
sys.path.insert(0, 'megademo')
OUT, A, B, ST = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
W, H, FPS, STEP, HOR = 800, 600, 30, .12, 468
FIRST = 10 * 16 * STEP                                   # the sketch begins with bar 10 of the tune
src = open('megademo/tools/mkart3.py').read(); FONT = src.split("FONT = '''")[1].split("'''")[0]
font = {e[0]: bytes.fromhex(e[2:]) for e in FONT.replace('\n', '|').split('|')}; font[' '] = bytes(5)
text = next(l.rstrip('\n')[2:] for l in open('megademo/text/part3.txt') if l[0] == 'Y')
pat, order, o = {}, [], 0
for l in open('megademo/music/part3.txt'):
    if l[0] == '#': continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); pat[k] = v
def hexc(s): return np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], float)
RING = [hexc(c) for c in ('ffffff', 'ffe21a', '3affa0', '35d0ff', '6a7cff', 'd85aff', 'ff5a90', 'ffffff')]
cache = {}
def ball(d, h, fl, dim=0):
    k = (d, h, fl, dim)
    if k in cache: return cache[k]
    p = h * 7 / 64; own = RING[int(p)] * (1 - p % 1) + RING[int(p) + 1] * (p % 1); own = own + (255 - own) * fl * .16
    n = d + 2; Q = 4; v = (np.arange(n * Q) + .5) / Q - n / 2; X, Y = np.meshgrid(v, v); r = d / 2; q = (X * X + Y * Y) / r / r; ins = q < 1; Z = np.sqrt(np.clip(1 - q, 0, 1))
    nl = np.clip((-.42 * X - .55 * Y) / r / 1 + .72 * Z, 0, 1); sh = np.clip(.2 + .86 * nl, 0, 1); sp = np.clip((nl - .86) / .13, 0, 1) ** 1.6
    c = own * sh[..., None]; c = c + (255 - c) * sp[..., None]; f = lambda a: a.reshape(n, Q, n, Q, -1).mean((1, 3)); al = f(ins[..., None] * 1.); c = f(c * ins[..., None]) / np.maximum(al, .01)
    if dim: c = c[::-1]; al = al[::-1] * .34; m = max(4, int(n * .6)); im = Image.fromarray(np.dstack([c, al * 255]).clip(0, 255).astype(np.uint8), 'RGBA').resize((n, m), 1)
    else: im = Image.fromarray(np.dstack([c, al * 255]).clip(0, 255).astype(np.uint8), 'RGBA')
    cache[k] = im; return im
P = [[(190, 60), (350, 60), (350, 88), (240, 88), (240, 104), (330, 104), (330, 130), (240, 130), (240, 146), (350, 146), (350, 174), (190, 174)],
     [(385, 60), (545, 60), (545, 88), (433, 88), (433, 104), (545, 104), (545, 174), (385, 174), (385, 146), (497, 146), (497, 130), (385, 130)], [(580, 60), (630, 60), (630, 174), (580, 174)]]
LT = 22
def lx(x, y, s): return 400 + (x - 410) * (1.03 - .28 * y / 114) + (116 - 103 * y / 114) * s
def logo(s):
    k = ('L', round(s, 3))
    if k in cache: return cache[k]
    def cov(w):
        S = 2; f = cairo.ImageSurface(cairo.FORMAT_A8, W * S, 160 * S); c = cairo.Context(f); c.scale(S, S)
        for q in P:
            for i, (x, y) in enumerate(q): (c.line_to if i else c.move_to)(lx(x, y - 60, s), y - 60 + 15)
            c.close_path()
        if w: c.set_line_width(w); c.stroke_preserve() if w > 5 else c.stroke()
        c.fill(); f.flush(); return (np.ndarray((160 * S, f.get_stride()), np.uint8, bytes(f.get_data()))[:, :W * S].astype(float) / 255).reshape(160, S, W, S).mean((1, 3))
    out, fill, ed = cov(11), cov(0), cov(3); M = [hexc(c) for c in ('f4fbff', '7fb4e8', '1c3f86', 'e8f4ff', '5a8ac8')]; y = np.clip((np.arange(160) - 15) / 114, 0, .999) * 4
    m = np.array([M[int(v)] * (1 - v % 1) + M[int(v) + 1] * (v % 1) for v in y])[:, None]; c = np.zeros((160, W, 3)) + [10, 20, 48]
    c = c * (1 - fill[..., None]) + m * fill[..., None]; e = np.minimum(ed, fill)[..., None]; c = c * (1 - e) + 255 * e
    im = Image.fromarray(np.dstack([c, out * 255]).clip(0, 255).astype(np.uint8), 'RGBA'); r = np.asarray(im)[::-1].astype(float); r = r.copy(); r[..., 3] *= (np.linspace(.42, .05, 160))[:, None]
    cache[k] = (im, Image.fromarray(r.astype(np.uint8), 'RGBA').resize((W, 88), 1)); return cache[k]
sm = lambda v: (lambda x: x * x * (3 - 2 * x))(min(1, max(0, v)))
rnd = np.random.RandomState(7); stars = np.stack([rnd.uniform(-1, 1, 420) * 900, rnd.uniform(-1, 1, 420) * 620, rnd.uniform(0, 1, 420)], 1)
SKIES = [('0b1a52', '2a3f9a'), ('2a0b4e', '8a3a9a'), ('062a3e', '1f8a8e'), ('3a0b2e', 'b0465a')]
NB = [110]
def section(b):                                          # which shape in which bars, and what the balls do
    if b < 12: return 'wave'
    if b < 20: return 'ring'
    if b < 28: return 'wave'
    if b < 36: return 'twist'
    if b < 44: return 'hop'
    return 'ball'
def place(form, p, r, k, t, kick):                       # p: along the line 0..800; r: the dot's row 0..6; -> x, y, size, depth
    if form == 'wave':
        th = 2 * math.pi * (t / 1.28 + .34 * p / 800); y0 = 292 + 92 * math.sin(th - .452); s = 11.6 + 6.2 * math.sin(th + 1.31); return p, y0 + r * s, 17 + (s - 5.4) * .72, 1
    if form == 'ring':
        a = (p - 400) / 330; z = math.cos(a); q = .62 + .38 * z; return 400 + 352 * math.sin(a), 262 + 108 * z + (r - 3) * 17.5 * q, 9 + 15 * (z + 1) / 2, z
    if form == 'twist':
        f = 1.25 * math.sin(2 * math.pi * (t / 3.84 + p / 1100)); z = (r - 3) / 3 * math.sin(f); return p, 315 + 34 * math.sin(2 * math.pi * (t / 5.1 + p / 800)) + (r - 3) * 22 * math.cos(f) , 20 + 6 * z, z
    if form == 'hop':
        c = int(p // 168); j = abs(math.sin(math.pi * ((t / .48 + c * .25) % 1))); return p, 262 + (r - 0) * 18.5 + 44 * (1 - j), 23, 1
    n = NB[0]; i = k % n; zz = 1 - 2 * (i + .5) / n; a = i * 2.39996 + t * 1.6; R = 112 + 20 * kick; rr = math.sqrt(1 - zz * zz); X, Y, Z = rr * math.cos(a), zz, rr * math.sin(a); c, s = math.cos(.5), math.sin(.5)
    Y, Z = Y * c - Z * s, Y * s + Z * c; return 400 + R * 1.25 * X, 318 + R * Y, 18 + 8 * Z, Z
def frame(n):
    t = FIRST + n / FPS; st = t / STEP; b = int(st // 16) ; bar = order[b]; i = st % 16
    hit = lambda mark: max([math.exp(-(i - j + (16 if j > i else 0)) / 1.6) for j, x in enumerate(pat[bar[0]]) if x[-1] == mark and j <= i] + [0])
    kick, snare = hit('k'), hit('s'); sec = (b - 4) / 8; k0 = int(sec) % 4; w = sm((((b - 4) % 8) + i / 16 - 7) / 1)
    lo = hexc(SKIES[k0][0]) * (1 - w) + hexc(SKIES[(k0 + 1) % 4][0]) * w; hi = hexc(SKIES[k0][1]) * (1 - w) + hexc(SKIES[(k0 + 1) % 4][1]) * w
    y = np.arange(H); sky = np.clip(y / HOR, 0, 1) ** 2.2; c = lo * .18 * (1 - sky)[:, None] + (hi * (.82 + .18 * kick)) * sky[:, None]
    fl = np.clip((y - HOR) / (H - HOR), 0, 1); c = np.where((y >= HOR)[:, None], hi * .5 * (1 - fl)[:, None] ** 1.5 + lo * .12, c); im = np.repeat(c[:, None], W, 1)
    z = (stars[:, 2] - t * .16) % 1 + .04; X = 400 + stars[:, 0] * .3 / z; Y = 210 + stars[:, 1] * .3 / z; br = np.clip((1.04 - z) * 1.6, 0, 1) * 255
    for x, q, v, d in zip(X, Y, br, z):
        if 1 <= x < W - 2 and 1 <= q < HOR - 2:
            x, q = int(x), int(q); im[q, x] = np.maximum(im[q, x], v)
            if d < .42: im[q:q + 2, x:x + 2] = np.maximum(im[q:q + 2, x:x + 2], v)
            if HOR + (HOR - q) * .5 < H - 1: im[int(HOR + (HOR - q) * .5), x] += v * .18
    im[HOR:HOR + 1] += 50 + 60 * kick; im = Image.fromarray(im.clip(0, 255).astype(np.uint8)).convert('RGBA'); s = math.sin(2 * math.pi * t / 1.28); L, R = logo(round(s * 58) / 58)
    # the text stands still while the balls are a sphere
    speed = 534; BR = (44 * 16 - 8) * STEP; run = min(t, BR) - FIRST; sx = run * speed + 5200; form = section(b); nxt = section(b + 1); m = 0
    if nxt != form: m = sm((i - 8) / 8)
    if form == 'ball': m = sm((st - 50 * 16) / 16); nxt = 'wave'
    D = []; idx = 0; ringy = 'ring' in (form, nxt); lo_p, hi_p = (-640, 1440) if ringy else (-20, 820)
    for ci in range(int((sx + lo_p) // 28), int((sx + hi_p) // 28) + 1):
        ch = ci // 6
        if ci % 6 == 5 or not 0 <= ch < len(text): continue
        bits = font[text[ch]][ci % 6]; p = ci * 28 - sx
        for r in range(7):
            if not bits >> r & 1: continue
            if 'ball' in (form, nxt) and not -20 < p < 820: continue
            k = idx if 'ball' in (form, nxt) else (ci * 7 + r) * 37; idx += 1; pts = [(q, place(f, p, r, k, t, kick)) for q, f in ((1 - m, form), (m, nxt)) if q > 0]
            if any(f != 'ring' and q > .5 for q, f in ((1 - m, form), (m, nxt))) and not -20 < p < 820: continue
            x, yy, d, zz = (sum(q * v[j] for q, v in pts) for j in range(4)); burst = math.sin(math.pi * m) * (90 if 'ball' in (form, nxt) else 26)
            x += burst * math.sin(k * 1.7); yy += burst * math.cos(k * 2.3) - 13 * kick * (1 if zz > 0 else .3) * (.5 + .5 * math.sin(p / 60 + b)); D.append((zz, x, yy, d))
    if 'ball' in (form, nxt):                            # the sphere needs more balls than the letters have: they fly in
        e = m if nxt == 'ball' else 1 - m
        for k in range(idx, NB[0]):
            x, yy, d, zz = place('ball', 0, 0, k, t, kick); a = k * 2.4; g = 1 - e; D.append((zz, x + 760 * g * math.cos(a), yy - 520 * g * abs(math.sin(a)) - 60 * g, d))
    D.sort(key=lambda q: q[0])
    for zz, x, yy, d in D:                               # the floor
        ry = HOR + (HOR - yy) * .5 + 6
        if ry < HOR or not -14 < x < W + 14: continue
        q = ball(max(6, int(d)), int((yy - 180) * 64 / 154) % 64, 0, 1); im.paste(q, (int(x - q.width / 2), int(ry - q.height / 2)), q)
    def put(q0, q1):
        for zz, x, yy, d in D:
            if q0 <= zz < q1 and -14 < x < W + 14: q = ball(max(6, int(d)), int((yy - 180) * 64 / 154) % 64, round(snare * 4)); im.paste(q, (int(x - q.width / 2), int(yy - q.height / 2)), q)
    put(-2, -.05) if ringy else None
    im.alpha_composite(L, (0, LT - 15))
    put(-.05, 2) if ringy else put(-2, 2)
    g = (i / 8 + (0 if snare > .02 else 0)) % 1; c = cairo.ImageSurface(cairo.FORMAT_ARGB32, 40, 40); x = cairo.Context(c); x.set_source_rgba(1, 1, 1, math.sin(math.pi * g)); x.move_to(20, 2)
    for j in range(1, 9): q = 18 if j % 2 == 0 else 2.6; x.line_to(20 + q * math.sin(j * math.pi / 4), 20 - q * math.cos(j * math.pi / 4))
    x.fill(); c.flush(); G = Image.frombuffer('RGBA', (40, 40), bytes(c.get_data()), 'raw', 'BGRA', 0, 1); gx = lx(190 + 440 * g, 0, s); im.alpha_composite(G, (max(0, min(760, int(gx - 20))), max(0, LT - 20)))
    im.convert('RGB').save('%s/%05d.png' % (OUT, n))
for n in range(A, B, ST): frame(n)
