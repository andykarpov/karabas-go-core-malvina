#!/usr/bin/env python3
"""Part 4: the dancer (the poses of tools/poses4.npz, made smooth in shape and in time), the light of two lamps, the letters.   mkart4.py text out.h dir"""
import sys, subprocess
from kit import *
txt, hdr, out = sys.argv[1:4]; text = open(txt).read().strip('\n').replace('{40}', 'a').replace('{%}', 'v').replace('{96}', 'n'); o = ''; HERE = os.path.dirname(os.path.abspath(__file__)); X, Y = grid()
# ---------------------------------------------------------------- the dancer
z = np.load(HERE + '/poses4.npz'); P = np.unpackbits(z['P'], axis=2)[:, :, :120].astype(float); CN = z['n']; LEN = (58, 58, 58, 40); CYC = (1, 0, 1, 0)
HH, WW = 147, 120; gy, gx = np.meshgrid(np.fft.fftfreq(HH), np.fft.rfftfreq(WW), indexing='ij')
def ft(a, r): return np.fft.irfft2(np.fft.rfft2(a) * np.exp(-2 * (math.pi * r) ** 2 * (gx * gx + gy * gy)), (HH, WW))
def far(m):                               # how far to the edge, inside more than 0; up to 14
    p = np.pad(m > .5, 15); d = np.full(p.shape, 15.0); q = np.full(p.shape, 15.0)
    for dy in range(-14, 15):
        for dx in range(-14, 15):
            r = math.hypot(dx, dy)
            if r <= 14: s = np.roll(p, (dy, dx), (0, 1)); d = np.where(s, np.minimum(d, r), d); q = np.where(~s, np.minimum(q, r), q)
    return (np.where(p, q - .5, .5 - d))[15:-15, 15:-15]
def warp(a, u, v):                        # a at x + u, y + v
    y, x = np.meshgrid(np.arange(HH), np.arange(WW), indexing='ij'); x = np.clip(x + u, 0, WW - 1.001); y = np.clip(y + v, 0, HH - 1.001); i, j = y.astype(int), x.astype(int); f, g = y - i, x - j
    return (a[i, j] * (1 - g) + a[i, j + 1] * g) * (1 - f) + (a[i + 1, j] * (1 - g) + a[i + 1, j + 1] * g) * f
def flow(a, b):                           # b(x + u) = a(x); from the coarse to the fine
    u = v = np.zeros((HH, WW))
    for r, k, n in ((9, 9, 40), (5, 6, 40), (3, 4, 50), (1.5, 2.6, 60)):
        A, B = ft(a, r), ft(b, r)
        for _ in range(n):
            w = warp(B, u, v); e = A - w; dy, dx = np.gradient((A + w) / 2); q = dx * dx + dy * dy + e * e * .25 + 1e-5; u = ft(u + e * dx / q, k); v = ft(v + e * dy / q, k)
    return u, v
def parts_(m, v, diag):                   # the connected pieces of m == v
    left_ = {(int(y), int(x)) for y, x in zip(*np.nonzero(m == v))}; r = []
    while left_:
        q = [left_.pop()]; c = list(q)
        while q:
            y, x = q.pop()
            for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)) + (((1, 1), (1, -1), (-1, 1), (-1, -1)) if diag else ()):
                if (y + dy, x + dx) in left_: left_.remove((y + dy, x + dx)); q.append((y + dy, x + dx)); c.append((y + dy, x + dx))
        r.append(c)
    return sorted(r, key=len)
for m in P:                               # a hand that has come off is put back; specks and slits are closed
    ps = parts_(m, 1, 1)
    for c in ps[:-1]:
        if len(c) < 2 or min(y for y, x in c) > 40: 
            for y, x in c: m[y, x] = 0
            continue
        body = ps[-1]; y, x, v, u = min(((y, x, v, u) for y, x in c for v, u in body if abs(v - y) < 3), key=lambda t: abs(t[1] - t[3]) + 4 * abs(t[0] - t[2]), default=(0, 0, 0, 0)); n = abs(u - x)
        for i in range(1, n): m[round(y + (v - y) * i / n), x + (u - x) * i // n] = 1
    for c in parts_(m, 0, 0)[:-1]:
        if len(c) < 13:
            for y, x in c: m[y, x] = 1
def limbs(m):                             # the arms: thinner than a body, long enough, above the knees
    b = far(m) > 4.4; op = np.zeros_like(m, bool)
    for dy in range(-5, 6):
        for dx in range(-5, 6):
            if dy * dy + dx * dx <= 27: op |= np.roll(b, (dy, dx), (0, 1))
    r = np.zeros_like(m)
    for c in parts_(((m > .5) & ~op) * 1., 1, 1):
        if len(c) >= 14 and min(y for y, x in c) < 92:
            for y, x in c: r[y, x] = 1
    return r
def thick(m):                             # on the Spectrum's grid an arm is one or two dots: it gets the thickness of an arm along its middle
    a = limbs(m); d = far(ft(m, .8))
    if not a.any(): return d
    e = far(a); top = np.max([np.roll(e, (dy, dx), (0, 1)) for dy in range(-2, 3) for dx in range(-2, 3)], 0); mid = ((a > .5) & (e >= top - .6)) * 1.
    return np.maximum(d, np.maximum(e + 1.1, far(mid) + 2.9))
S = []; CACHE = out + '/../morph4.npy'
for p in [] if os.path.exists(CACHE) and os.path.getmtime(CACHE) > max(os.path.getmtime(HERE + '/poses4.npz'), os.path.getmtime(__file__) if '-again' in sys.argv else 0) else P:
    S.append(thick(np.repeat(p, 3, 0)))
seqs, at = [], 0
for n, L, cyc in zip(CN, LEN, CYC) if S else []:
    s = S[at:at + n]; at += n; e = n if cyc else n - 1; fl = [flow((s[i] > 0) * 1.0, (s[(i + 1) % n] > 0) * 1.0) for i in range(e)]; bk = [flow((s[(i + 1) % n] > 0) * 1.0, (s[i] > 0) * 1.0) for i in range(e)]
    # each pose with its neighbours moved onto it: the noise of the edge goes, what one frame has lost comes back
    c = []
    for i in range(n):
        q = [s[i], s[i]]
        if cyc or i + 1 < n: q.append(warp(s[(i + 1) % n], *fl[i]))
        if cyc or i: q.append(warp(s[i - 1], *bk[i - 1]))
        c.append(np.maximum(sum(q) / len(q), s[i] - .7))      # but an arm that the neighbours have not stays
    r = []
    for j in range(L):
        t = j * e / (L if cyc else L - 1); i = min(int(t), e - 1); f = t - i; A, B = c[i], c[(i + 1) % n]; A = warp(A, -f * fl[i][0], -f * fl[i][1]); B = warp(B, -(1 - f) * bk[i][0], -(1 - f) * bk[i][1]); r.append(np.maximum((1 - f) * A + f * B, np.maximum(A - 2.4 * f, B - 2.4 * (1 - f))))      # what one of the two has goes thin and away, it does not vanish
    seqs.append(r)
if S: np.save(CACHE, np.concatenate(seqs).astype(np.float32))
q = np.load(CACHE); seqs = [q[sum(LEN[:i]):sum(LEN[:i + 1])] for i in range(4)]
Z = 3; GW, GH = 384, 446; OX = 12
def big_(d):                              # three times as large, a smooth edge; what is left of an arm that has gone is taken away
    d = d.copy(); b = d > 1.7; o = np.zeros_like(b)
    for dy in range(-3, 4):
        for dx in range(-3, 4):
            if dy * dy + dx * dx <= 9: o |= np.roll(b, (dy, dx), (0, 1))
    for c in parts_(((d > -.2) & ~o) * 1, 1, 1):      # an arm goes while it is still an arm: it does not become a thread
        if len(c) >= 14 and min(y for y, x in c) < 92:
            for y, x in c: d[y, x] = -3
    for c in parts_((d > -.5) * 1, 1, 1)[:-1]:
        if len(c) < 200:
            for y, x in c: d[max(0, y - 1):y + 2, max(0, x - 1):x + 2] = -3
    a = np.asarray(Image.fromarray(d.astype(np.float32), 'F').resize((WW * Z, HH * Z), Image.BICUBIC)).astype(float); f = np.zeros((GH, GW)) - 42; f[8:GH, OX:OX + WW * Z] = (a * Z)[:GH - 8]
    k = np.fft.rfft2(f); yy, xx = np.meshgrid(np.fft.fftfreq(GH), np.fft.rfftfreq(GW), indexing='ij'); f = np.fft.irfft2(k * np.exp(-2 * (math.pi ** 2) * (1.9 ** 2 * xx * xx + 4.6 ** 2 * yy * yy)), (GH, GW)) + .2; dy, dx = np.gradient(f); return f / np.clip(np.hypot(dx, dy), .55, 1.2)
def draw(d, g1):                          # 0 clear, 1 where she was a moment ago, 2..4 the light around, 5 the edge, 6..14 from the light of the edge to the body, 15 the body
    ix = np.where(g1 > 0, 1, 0); ix = np.where(d > -7.5, np.maximum(ix, 0) * (d < -5) + 2 * (d >= -5), ix); ix = np.where(d > -2.6, 3, ix); ix = np.where(d > -1.1, 4, ix); ix = np.where(d > -.35, 5, ix)
    return np.where(d > .35, np.clip(6 + np.floor((d - .35) * 2.6), 6, 15), ix).astype(np.uint8)
pieces = []; sheet = []; segs = 0
for r, cyc in zip(seqs, CYC):
    f = [big_(d) for d in r]
    for j in range(len(f)):
        k = lambda n: f[(j - n) % len(f)] if cyc else f[max(0, j - n)]
        ix = draw(f[j], k(7)); body = b''; head = []
        for x in range(0, GW, 32):
            c = ix[:, x:x + 32]; y = np.nonzero(c.any(1))[0]
            for w in np.split(y, np.nonzero(np.diff(y) > 8)[0] + 1) if len(y) else []:
                y0, y1 = int(w[0]), int(w[-1]) + 1; f6 = (c[y0:y1] == 15).all(1); cut = []; i = 0          # where it is all body, the blitter copies its cloth
                while i < y1 - y0:
                    j = i
                    while j < y1 - y0 and f6[j] == f6[i]: j += 1
                    if f6[i] and j - i >= 12: cut.append((1, y0 + i, j - i))
                    elif cut and not cut[-1][0]: cut[-1] = (0, cut[-1][1], cut[-1][2] + j - i)
                    else: cut.append((0, y0 + i, j - i))
                    i = j
                for k_, a_, n_ in cut:
                    head += [x + k_, a_, n_]; q = c[a_:a_ + n_]; body += b'' if k_ else (q[:, ::2] << 4 | q[:, 1::2]).astype(np.uint8).tobytes()
        segs += len(head) // 3; parts = [[] for _ in range(8)]; p = 0; full = sum(h * 16 for x, y, h in zip(*[iter(head)] * 3) if not x & 1)          # eight pieces, each to be unpacked by itself
        for x, y, h in zip(*[iter(head)] * 3): n = 0 if x & 1 else h * 16; parts[min(7, p * 8 // max(full, 1))].append((x, y, h, body[p:p + n])); p += n
        for q in parts: pieces.append(struct.pack('>h', len(q)) + b''.join(struct.pack('>hhh', *s[:3]) for s in q) + b''.join(s[3] for s in q))
        if len(sheet) < 400: sheet.append(ix)
open(out + '/../dance4.raw', 'wb').write(struct.pack('>I', len(pieces)) + b''.join(struct.pack('>I', len(p)) for p in pieces) + b''.join(pieces)); subprocess.check_call([out + '/../lzpack', '-f', out + '/../dance4.raw', out + '/dance4.bin'])
print('dancer: %d frames, %d bytes, the longest %d, packed %d, in the video memory %d' % (len(pieces) // 8, sum(map(len, pieces)), max(map(len, pieces)), os.path.getsize(out + '/dance4.bin'), 4 * sum(map(len, pieces))), 'strips', segs)
np.save(out + '/../dance4.npy', np.array(sheet[::4]))
o += '#define GIRL_W %d\n#define GIRL_H %d\n#define GIRLS %d\n#define GIRL_MAX %d\n#define SEGS4 %d\nstatic const uint8_t clip4[4] = {%s};\n' % (GW, GH, len(pieces) // 8, max(map(len, pieces)) + 3 & ~3, segs, ','.join(map(str, LEN)))
# ---------------------------------------------------------------- the stage: a place says which ray of the left lamp (9), which of the right one (9), how much light (3); the palette does the rest
FL = 446; d = Y - FL; Yv = np.where(d < 0, Y, FL - d * 1.6); B = bayer(H, W); B2 = np.roll(B.T[:H, :W] if False else np.roll(bayer(H, W)[:, ::-1], 3, 0), 5, 1); B3 = np.roll(bayer(H, W)[::-1], 2, 1)
def ray(x0, B): return np.clip((np.degrees(np.arctan2(X - x0, Yv + 60)) - (LO if x0 < 400 else -HI)) / (HI - LO) * 8 + B, 0, 8.99).astype(int)
LO, HI = -26, 62; r1, r2 = ray(130, B), ray(670, B2)
hz = np.exp(-np.abs(d) / 60) * .25; k = np.where(d < 0, .95 - .62 * np.clip(Y / FL, 0, 1) + hz, .42 * (1 - d / 154) ** 1.3 + hz * .6); sh = np.exp(-(((X - 400) / 95) ** 2 + (d / 13) ** 2) ** 1.5) * (d > -8); k = k * (1 - .85 * sh); k = np.clip(k, 0, 1); z_ = np.where(k > .44, 1 + ((k - .44) / .56 > B3), (k / .44 > B3) * 1).astype(int); ix = z_ * 81 + r1 * 9 + r2
f, c = surf(); c.set_source_rgb(1, 1, 1)
for x in range(-1400, 2300, 90): c.move_to(400 + (x - 400) * .34, FL); c.line_to(x, H); c.set_line_width(1.3); c.set_source_rgba(1, 1, 1, .7); c.stroke()
for i in range(7): y = FL + 154 * (i / 6) ** 1.9 + .6; c.move_to(0, y); c.line_to(W, y); c.set_source_rgba(1, 1, 1, .95 if not i else .7); c.stroke()
g = down(img(f))[..., 3] / 255 * np.where(d >= -1, 1, 0) * (.5 + .5 * np.clip(1 - np.abs(X - 400) / 520, 0, 1)); q = np.clip(g * 8 + B - .5, 0, 7.99).astype(int); ix = np.where(q > 0, 243 + q, ix); save(out, 'stage4', ix.astype(np.uint8))
# ---------------------------------------------------------------- the letters; # is drawn by the program
cs = chars(text); pics = {' ': (None, 26, 0), '#': (None, 62, 0)}; LH = 104
def small(t, w, size): return lambda c: [path(c, a, x, y, s, mid=False, rot=0) for a, x, y, s in t]
SIGN = dict(a=[('40', 0, 50, 46)], n=[('96', 0, 50, 46)], v=[('%', 0, 28, 28), ('VOL', 0, 50, 20)])
for ch in cs[1:]:
    if ch == '#': continue
    f, c = surf(140, LH, 4); c.translate(20, 34)
    if ch in SIGN:
        for a, x, y, s in SIGN[ch]: c.select_font_face(FONT, 0, 1); c.set_font_size(s); adv = max(c.text_extents(a).x_advance, 0); c.move_to(x, y); c.text_path(a)
    else: c.select_font_face(FONT, 0, 1); c.set_font_size(56); adv = c.text_extents(ch).x_advance; c.move_to(0, 50); c.text_path(ch)
    both(c, lin(8, 52, 'ffffff', 'a8f0ff', '2a9aff') if ch not in SIGN else lin(8, 52, 'fffbe0', 'ffd83a', 'ff8a1a'), '0a0a34', 7); a, x0 = trim(down(img(f), 4)); pics[ch] = (a, int(adv) + 5, x0 - 20)
o += cfont(out, 'abc4', cs, pics, LH) + carr('text4', text + ' ' * 30, cs) + '#define METER4 %d\n' % cs.index('#')
o += '#define RAYS4 9\n'; header(hdr, o)
