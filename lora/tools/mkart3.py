#!/usr/bin/env python3
"""Part 3: the evening sea (its glints live by the palette), the bottle, the letters turned to 40 sides.   mkart3.py text out.h dir"""
import sys
from kit import *
txt, hdr, out = sys.argv[1:4]; text = open(txt).read().strip(); o = ''; X, Y = grid(); hz = 350
# the sky and the sea under it
a = np.where((Y < hz)[..., None], ramp(Y / hz, ['040a30', '0c2a7a', '2a5cc8', '8a7ad0', 'ffa878']), 0.); g = np.exp(-((X - 400) ** 2 / 60000 + (Y - hz) ** 2 / 9000)) * (Y < hz); a += g[..., None] * [90, 60, 10]
s, c = surf(); r = random.Random(12)
for _ in range(240): d = r.random(); y = r.uniform(0, 250); c.set_source_rgba(.75 + .25 * r.random(), .85, 1, (.25 + .75 * d) * (1 - y / 300)); c.arc(r.uniform(0, W), y, .45 + d ** 3, 0, 7); c.fill()
a = over(a, down(img(s))); f = a.copy(); rng = np.random.default_rng(3); hh = H - hz
for i in range(hh):
    d = i / hh; src = max(0, min(hz - 1, int(hz - 1 - i * 1.12 - 2 * math.sin(i / (2.2 + 9 * d)) * (1 + 3 * d)))); dx = int((1.2 + 9 * d) * math.sin(i / (2 + 6 * d) + 1)); w = .74 * (1 - d) + .16
    a[hz + i] = np.roll(f[src], dx, 0) * [w * .55, w * .85, w * 1.05] + np.array([3, 16, 52]) * (1 - .5 * d)
# 216 colours for the still picture, 40 for the glints: 20 moments x 2 (bright and pale) over a mean colour of the sea
ix, pal = clut(a, 216); GL_ = np.zeros((hh, W), np.uint8)
for _ in range(1500):
    d = rng.random() ** 1.3; y = int(d * hh); near = np.exp(-((rng.random() * W - 400) / 1e9) ** 2); x = rng.normal(400, 130 + 330 * d) if rng.random() < .7 else rng.random() * W; L = int(3 + 16 * d * rng.random() + 5 * rng.random()); th = 1 + int(d * 2.4 * rng.random()); m = min(4, int(d * 5)) * 8 + rng.integers(8)
    for t in range(th):
        for k in range(L):
            xx = int(x) + k + t * 2
            if 0 <= xx < W and y + t < hh: GL_[y + t, xx] = 1 + m
sea = ix[hz:]; sea[GL_ > 0] = 215 + GL_[GL_ > 0]; o += 'static const uint32_t glint3[5] = {%s};\n' % ','.join('0x%02X%02X%02X' % tuple(int(v) for v in a[hz + int((i + .5) * hh / 5)].mean(0)) for i in range(5)); save(out, 'sea3', ix); save(out, 'pal3', pal32(pal)); v = pal[np.minimum(ix, 215)]; v[ix > 215] = [255, 240, 200]; view(v, out + '/../sea3.png')
# the bottle upright, twice as large: 256 x 480; the water is at the line 360 (from its neck's end down)
MW, MH, S = 256, 480, 4; x, y = np.meshgrid((np.arange(MW * 2) + .5) / 4 - 64, (np.arange(MH * 2) + .5) / 4); q = 180 - y; ac = x
kn = [(-70, 0), (-69, 46), (-62, 54), (40, 54), (66, 46), (88, 27), (106, 18), (150, 15), (152, 19), (164, 19), (166, 15), (172, 15), (173, 0)]; R = np.interp(q, *zip(*kn), left=0, right=0); n = np.clip(ac / np.maximum(R, 1e-3), -1, 1); zz = np.sqrt(np.clip(1 - n * n, 0, 1))
hl = np.exp(-((n + .55) / .1) ** 2) * .95 + np.exp(-((n - .72) / .06) ** 2) * .5; body = np.array([20, 120, 60]) * (.35 + .75 * zz[..., None]) + np.array([90, 200, 90]) * ((1 - zz) ** 2)[..., None]; body += np.array([60, 90, 20]) * np.clip(.4 - n, 0, 1)[..., None]
liq = (q < 58) & (q > -66) & (np.abs(ac) < R - 4); body = np.where(liq[..., None], body * .72 + np.array([10, 40, 6]), body)
lab = (q > -44) & (q < 24); pap = np.array([250, 226, 160]) * (.35 + .7 * np.clip(-.35 * n + .9 * zz, 0, 1))[..., None]; body = np.where(lab[..., None], pap, body); ed = lab & ((q < -40) | (q > 20)); body = np.where(ed[..., None], np.array([170, 30, 40]) * (.4 + .7 * zz)[..., None], body); cap = q > 152; body = np.where(cap[..., None], np.array([200, 150, 60]) * (.35 + .8 * zz)[..., None], body)
f, c = surf(MW // 2, MH // 2, 4); path(c, 'E.S.I.', 64, 180 + 5, 26, 'DejaVu Serif'); c.set_source_rgb(.45, .05, .1); c.fill(); t = img(f); k = t[..., 3:] / 255; body = body * (1 - k) + t[..., :3] * k * (.4 + .7 * zz[..., None])
body += hl[..., None] * 215 * np.where(lab, .25, 1)[..., None]; bt = np.dstack([np.clip(body, 0, 255), np.clip((R - np.abs(ac)) * 1.4 + .5, 0, 1) * np.where(lab | cap, 255, 240) * (R > 0)]); m = down(bt, 2); m[..., 3] = blur(m[..., 3], .7); save(out, 'bottle3', argb(m, 0)); view(m, out + '/../bottle3.png')
# the letters: each turned to 40 sides, from -94 to 94 degrees; {width, height, left, top} from its middle, then 4 bits a pixel
TURNS = 40; cs = chars(text); adv = {}; o += '#define TURNS3 %d\n#define CHARS3 %d\n' % (TURNS, len(cs)); face = toy(46, 'Lato', 1); total = 0
for part in range(4):
    heads, body = b'', b''
    for ti in range(part * TURNS // 4, (part + 1) * TURNS // 4):
        an = math.radians(-94 + 188 * ti / (TURNS - 1))
        for ch in cs:
            f, k = surf(80, 80, 4); ad = face(k, ch); k.new_path(); adv[ch] = ad; k.translate(40, 40); k.rotate(an); k.translate(-ad / 2, 0); face(k, ch); p = k.copy_path(); k.identity_matrix(); k.scale(4, 4); k.set_source_rgb(1, 1, 1); k.new_path(); k.append_path(p) if False else None
            k.translate(40, 40); k.rotate(an); k.translate(-ad / 2, 0); face(k, ch); k.fill_preserve(); F = down(img(f), 4)[..., 3] / 255; k.set_line_width(6); k.stroke(); L = np.maximum(down(img(f), 4)[..., 3] / 255, F)
            j = np.where(F > 1 / 16, np.clip(np.round(8 + F * 7), 8, 15), np.where(L > 1 / 14, np.clip(np.round(L * 7), 1, 7), 0)).astype(np.uint8)
            if not j.any(): heads += struct.pack('>hhhh', 0, 0, 0, 0); continue
            yy, xx = np.nonzero(j.any(1))[0], np.nonzero(j.any(0))[0]; x0, x1, y0, y1 = xx[0], xx[-1] + 1, yy[0], yy[-1] + 1; x1 += (x1 - x0) & 1; q = np.zeros((y1 - y0, x1 - x0), np.uint8); z = j[y0:y1, x0:x1]; q[:, :z.shape[1]] = z
            heads += struct.pack('>hhhh', x1 - x0, y1 - y0, x0 - 40, y0 - 40); body += (q[:, ::2] << 4 | q[:, 1::2]).astype(np.uint8).tobytes(); total += q.size
    save(out, 'ring3%c' % 'abcd'[part], heads + body)
print('ring letters', total, 'points'); gap = 7; o += '/* how far along the ring a letter goes: 65536 is the circle of 212 */\nstatic const uint16_t adv3[] = {%s};\n' % ','.join(str(int(((13 if ch == ' ' else adv[ch]) + gap) / 222 / 2 / math.pi * 65536)) for ch in cs)
o += carr('text3', text + ' ' * 12, cs); header(hdr, o)
