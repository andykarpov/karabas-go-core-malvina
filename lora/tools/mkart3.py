#!/usr/bin/env python3
"""Part 3: the evening sea (its glints live by the palette), the bottle, the letters at the 211 places of their ring.   mkart3.py text out.h dir"""
import sys
from kit import *
txt, hdr, out = sys.argv[1:4]; text = open(txt).read().strip(); o = ''; X, Y = grid(); hz = 350
# the sky and the sea under it
a = np.where((Y < hz)[..., None], ramp(Y / hz, ['040a30', '0c2a7a', '2a5cc8', '8a7ad0', 'ffa878']), 0.); g = np.exp(-((X - 400) ** 2 / 60000 + (Y - hz) ** 2 / 9000)) * (Y < hz); a += g[..., None] * [90, 60, 10]
s, c = surf(); r = random.Random(12)
for _ in range(240): d = r.random(); y = r.uniform(0, 250); c.set_source_rgba(.75 + .25 * r.random(), .85, 1, (.25 + .75 * d) * (1 - y / 300)); c.arc(r.uniform(0, W), y, .45 + d ** 3, 0, 7); c.fill()
f = a.copy(); a = over(a, down(img(s))); rng = np.random.default_rng(3); hh = H - hz
for i in range(hh):
    d = i / hh; src = max(0, min(hz - 1, int(hz - 1 - i * 1.12))); w = .74 * (1 - d) + .16
    a[hz + i] = f[src] * [w * .55, w * .85, w * 1.05] + np.array([3, 16, 52]) * (1 - .5 * d)
# a calm sea: the sun's way on it, wide soft swell, no lines
dd = np.linspace(0, 1, hh)[:, None]; xx = np.arange(W)[None] + .5; way = np.exp(-((xx - 400) / (46 + 150 * dd)) ** 2) * (1 - dd) ** 1.4; a[hz:] += way[..., None] * np.array([96, 58, 14])
def swell(sx, sy, k):
    n = rng.normal(size=(hh, W)); g1, g2 = np.meshgrid(np.fft.fftfreq(hh), np.fft.rfftfreq(W), indexing='ij'); n = np.fft.irfft2(np.fft.rfft2(n) * np.exp(-2 * math.pi ** 2 * ((g1 * sy) ** 2 + (g2 * sx) ** 2)), (hh, W)); return n / n.std() * k
n = swell(22, 1.3, 1) * np.clip(1 - dd * 3, 0, 1) + swell(48, 3, 1) * np.clip(1 - np.abs(dd - .35) * 3, 0, 1) + swell(90, 6, 1) * np.clip(dd * 2 - .6, 0, 1); a[hz:] += n[..., None] * np.array([3.2, 4.6, 7]) * (.45 + .9 * way[..., None])
# 216 colours for the still picture, 40 for the glints: 5 depths x 2 (a soft edge, the middle) x 4 moments. Small lenses of light, most of them on the sun's way
ix, pal = clut(a, 216); GL_ = np.zeros((hh, W), np.uint8)
for i in range(200):
    on = i < 160; d = rng.random() ** (1.9 if on else 1.1) * .93 + .012; y = d * hh; x = rng.normal(400, 34 + 120 * d) if on else rng.random() * W; L = (3 + 15 * d) * (.6 + .8 * rng.random()) * (1 if on else .6); T = .75 + 1.5 * d * (.6 + .6 * rng.random()); q = min(4, int(d * 5)) * 8 + rng.integers(4)
    for yy in range(max(0, int(y - T - 1)), min(hh, int(y + T + 2))):
        for x_ in range(max(0, int(x - L)), min(W, int(x + L) + 1)):
            u = (x_ + .5 - x) / L; e = 1 - u * u - ((yy + .5 - y - T * .5 * math.sin(u * 2.4 + i)) / T) ** 2
            if e > 0: GL_[yy, x_] = 1 + q + (4 if e > .5 and on else 0)
sea = ix[hz:]; sea[GL_ > 0] = 215 + GL_[GL_ > 0]; o += 'static const uint32_t glint3[5] = {%s};\n' % ','.join('0x%02X%02X%02X' % tuple(int(v) for v in a[hz:][(GL_ > 0) & ((GL_.astype(int) - 1) // 8 == i)].mean(0)) for i in range(5)); save(out, 'sea3', ix); save(out, 'pal3', pal32(pal)); v = pal[np.minimum(ix, 215)]; v[ix > 215] = v[ix > 215] * 0 + [150, 170, 220]; v[(ix > 215) & ((ix - 216) % 8 > 3)] = [255, 240, 200]; view(v, out + '/../sea3.png')
# the bottle upright, twice as large: 256 x 480; the water is at the line 360 (from its neck's end down)
MW, MH, S = 256, 480, 4; x, y = np.meshgrid((np.arange(MW * 2) + .5) / 4 - 64, (np.arange(MH * 2) + .5) / 4); q = 180 - y; ac = x
kn = [(-70, 0), (-69, 46), (-62, 54), (40, 54), (66, 46), (88, 27), (106, 18), (150, 15), (152, 19), (164, 19), (166, 15), (172, 15), (173, 0)]; R = np.interp(q, *zip(*kn), left=0, right=0); n = np.clip(ac / np.maximum(R, 1e-3), -1, 1); zz = np.sqrt(np.clip(1 - n * n, 0, 1))
hl = np.exp(-((n + .55) / .1) ** 2) * .95 + np.exp(-((n - .72) / .06) ** 2) * .5; body = np.array([20, 120, 60]) * (.35 + .75 * zz[..., None]) + np.array([90, 200, 90]) * ((1 - zz) ** 2)[..., None]; body += np.array([60, 90, 20]) * np.clip(.4 - n, 0, 1)[..., None]
liq = (q < 58) & (q > -66) & (np.abs(ac) < R - 4); body = np.where(liq[..., None], body * .72 + np.array([10, 40, 6]), body)
lab = (q > -44) & (q < 24); pap = np.array([250, 226, 160]) * (.35 + .7 * np.clip(-.35 * n + .9 * zz, 0, 1))[..., None]; body = np.where(lab[..., None], pap, body); ed = lab & ((q < -40) | (q > 20)); body = np.where(ed[..., None], np.array([170, 30, 40]) * (.4 + .7 * zz)[..., None], body); cap = q > 152; body = np.where(cap[..., None], np.array([200, 150, 60]) * (.35 + .8 * zz)[..., None], body)
f, c = surf(MW // 2, MH // 2, 4); path(c, 'E.S.I.', 64, 180 + 5, 26, 'DejaVu Serif'); c.set_source_rgb(.45, .05, .1); c.fill(); t = img(f); k = t[..., 3:] / 255; body = body * (1 - k) + t[..., :3] * k * (.4 + .7 * zz[..., None])
body += hl[..., None] * 215 * np.where(lab, .25, 1)[..., None]; bt = np.dstack([np.clip(body, 0, 255), np.clip((R - np.abs(ac)) * 1.4 + .5, 0, 1) * np.where(lab | cap, 255, 240) * (R > 0)]); m = down(bt, 2); m[..., 3] = blur(m[..., 3], .7); save(out, 'bottle3', argb(m, 0)); view(m, out + '/../bottle3.png')
# the letters go along the ring by one of its 211 places a frame, so each is drawn exactly there, between the pixels too, and nothing is rounded when it moves. The rarer ones
# are at every second or fourth place (between them the nearest is moved by whole pixels: near3, low3). A piece is five places of one letter; the letters in the order the text needs them, each from the right end on: {width, height, x, y on the screen} of each letter, then 4 bits a pixel
import subprocess, collections
N3 = 211; R3 = 202; S3 = 188 / (N3 - 1); PX = math.radians(S3) * R3; cs = chars(text); face = toy(40, 'Lato', 1); adv = {}; often = collections.Counter(text)
kinds = [ch for ch, _ in often.most_common() if ch != ' ']; full = set(kinds[:21]); step = {ch: 1 if i < 21 else 2 if i < 28 else 4 for i, ch in enumerate(kinds)}; cen = lambda i: (400 + R3 * math.sin(math.radians(-94 + S3 * i)), hz - R3 * math.cos(math.radians(-94 + S3 * i))); pieces = []; dots = [0, 0]; tall = 0
got = {ch: [] for ch in cs if ch != ' '}
for i in range(N3 - 1, -1, -1):
    X0, Y0 = cen(i); bx, by = int(X0) - 36, int(Y0) - 36
    for ch in cs:
        f, k = surf(72, 72, 4); ad = adv.setdefault(ch, face(k, ch)); k.new_path()
        if ch == ' ' or i % step[ch]: continue
        k.translate(X0 - bx, Y0 - by); k.rotate(math.radians(-94 + S3 * i)); k.translate(-ad / 2, 0); face(k, ch); k.set_source_rgb(1, 1, 1); k.fill_preserve(); F = down(img(f), 4)[..., 3] / 255; k.set_line_width(5.4); k.stroke(); L = np.maximum(down(img(f), 4)[..., 3] / 255, F)
        j = np.where(F > 1 / 16, np.clip(np.round(8 + F * 7), 8, 15), np.where(L > 1 / 14, np.clip(np.round(L * 7), 1, 7), 0)).astype(np.uint8)
        yy, xx = np.nonzero(j.any(1))[0], np.nonzero(j.any(0))[0]; x0, x1, y0, y1 = xx[0], xx[-1] + 1, yy[0], yy[-1] + 1; x1 += (x1 - x0) & 1; q = np.zeros((y1 - y0, x1 - x0), np.uint8); z = j[y0:y1, x0:x1]; q[:, :z.shape[1]] = z; tall = max(tall, y1 - y0)
        got[ch].append((struct.pack('>hhhh', x1 - x0, y1 - y0, bx + x0, by + y0), (q[:, ::2] << 4 | q[:, 1::2]).astype(np.uint8).tobytes())); dots[0] += q.size; dots[1] += q.size * (i % 4 == 0)
order = list(dict.fromkeys(ch for ch in text if ch != ' ')); ways = {ch: int(((11 if ch == ' ' else adv[ch]) + 6.5) / PX * 16 + .5) for ch in cs}; at = {}; p = 0
for a, b in zip(text, text[1:] + ' '): at.setdefault(a, p); p += (ways[a] + ways[b] + 16) >> 5
jobs = []
for ch in order:
    for n in range(0, len(got[ch]), 5): g = got[ch][n:n + 5]; pieces.append(b''.join(x for x, _ in g) + b''.join(y for _, y in g)); jobs.append('{%d,%d,%d,%d,%d}' % (cs.index(ch), step[ch], N3 - 1 - n * step[ch] if step[ch] < 4 else 208 - n * 4, len(g), at[ch] + n * step[ch]))
open(out + '/../ring3.raw', 'wb').write(struct.pack('>I', len(pieces)) + b''.join(struct.pack('>I', len(p)) for p in pieces) + b''.join(pieces)); subprocess.check_call([out + '/../lzpack', '-f', out + '/../ring3.raw', out + '/ring3.bin'])
for x in 'abcd':
    if os.path.exists(out + '/ring3%s.bin' % x): os.remove(out + '/ring3%s.bin' % x)
print('dancer: ring', len(cs), 'letters, often', ''.join(sorted(full)), sum(often[c] for c in full) / sum(v for c, v in often.items() if c != ' '), 'video memory', 2 * sum(dots), 'packed', os.path.getsize(out + '/ring3.bin'), 'the longest', max(map(len, pieces)), 'tallest', tall)
near = []
for i in range(N3):                       # for an odd place: which neighbour, moved by whole pixels, falls nearest
    b = []
    for d in (-1, 1):
        if 0 <= i + d < N3: x, y = cen(i)[0] - cen(i + d)[0], cen(i)[1] - cen(i + d)[1]; b.append((math.hypot(x - round(x), y - round(y)), d, round(x), round(y)))
    near.append('{%d,%d,%d}' % min(b)[1:])
low = ['{%d,%d}' % tuple(round(cen(i)[k] - cen(min(208, (i + 2) // 4 * 4))[k]) for k in (0, 1)) for i in range(N3)]      # the water's letters are at every fourth place
o += '/* the pieces: which letter, every which place, the first of them (the next are lower), how many; when it is needed, frames after the first letter */\ntypedef struct { uint8_t c, step, from, n; uint16_t when; } job3_t;\n#define JOBS3 %d\nstatic const job3_t job3[JOBS3] = {%s};\n' % (len(jobs), ','.join(jobs))
o += '#define PLACES3 %d\n#define CHARS3 %d\nstatic const int8_t near3[PLACES3][3] = {%s};\nstatic const int8_t low3[PLACES3][2] = {%s};\n' % (N3, len(cs), ','.join(near), ','.join(low))
o += '/* half of the way a letter takes on the ring, 32 to a place */\nstatic const uint8_t half3[] = {%s};\n' % ','.join(str(round(((11 if ch == ' ' else adv[ch]) + 6.5) / PX * 16)) for ch in cs)
o += carr('text3', text + ' ' * 12, cs); header(hdr, o)
