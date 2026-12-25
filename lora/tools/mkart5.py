#!/usr/bin/env python3
"""Part 5: the belts of colour (a map of phases), the lamps they are seen through, the gold balls, the letters.   mkart5.py text out.h dir"""
import sys
from kit import *
from o58_lora import DOT
txt, hdr, out = sys.argv[1:4]; text = ' '.join(open(txt).read().split('\n')).strip(); o = ''
MW, MH, MX, MY = 1024, 512, 112, 56          # the map is larger than the screen: rows are taken from it here and there
X, Y = grid(MW, MH); X -= MX; Y -= MY; x, y = (X - 400) / 1.35, (Y - 200); an = .5; u, v = x * math.cos(an) - y * math.sin(an), (x * math.sin(an) + y * math.cos(an)) * 1.75; d = np.sqrt(u * u + v * v)
t = d / 270 - .12 + .055 * np.sin(np.arctan2(v, u) * 2 + d / 55) * np.clip(d / 40, 0, 1) + .03 * np.sin(X / 47) + .03 * np.sin(Y / 31)
ix = np.floor((t * .8 % 1) * 128 + bayer(MH, MW)).astype(int) & 127; save(out, 'belt5', ix.astype(np.uint8))
o += '#define MAP5_W %d\n#define MAP5_H %d\n#define MAP5_X %d\n#define MAP5_Y %d\n' % (MW, MH, MX, MY)
# the lamps: what is not a lamp is dark, a light spot on each
C = 10; X, Y = grid(C * 8, C * 8); a, b = X % C - C / 2, Y % C - C / 2; q = np.sqrt(a * a + b * b); f = np.clip(1.12 - (q / 5.7) ** 4, .1, 1); hi = np.exp(-((a + 1.4) ** 2 + (b + 1.4) ** 2) / 2.6) * .42; m = np.zeros((C * 8, C * 8, 4)); al = 1 - (1 - (1 - f)) * (1 - hi); m[..., :3] = (255 * hi / np.maximum(al, 1e-6))[..., None]; m[..., 3] = al * 255; m = argb(m, 0); save(out, 'lamp5', np.tile(m[:C, :C], (1, 80)))
# the balls: 8 strengths of light, with a clear edge that wipes the last place
B = 20; g = np.zeros((8 * B, B, 4))
for i in range(8):
    s, c = surf(B, B, 8); k = i / 7; rg = cairo.RadialGradient(7.4, 7, .5, 10, 10, 8.4)
    for p, h in ((0, 'fffbe0'), (.3, 'ffd83a'), (.7, 'e88a0a'), (1, '7a3000')): z = np.array(hexc(h)); z = z * (.72 + .3 * k) + (1 - z) * .45 * k * k * (1 - p * .7); rg.add_color_stop_rgb(p, *np.clip(z, 0, 1))
    c.arc(10, 10, 7.9, 0, 7); c.set_source(rg); c.fill(); g[i * B:i * B + B] = down(img(s), 8)
save(out, 'ball5', argb(g)); ps = []; x = 34
for ch in 'THE LYRA II':
    r = DOT[ch].split(); w = len(r[0])
    for j, row in enumerate(r): ps += [(x + i * 23, j) for i, v in enumerate(row) if v == '1']
    x += (w - 1) * 23 + (40 if ch != ' ' else 14)
ps.sort(); sh = (800 - (ps[-1][0] + ps[0][0])) // 2; o += '#define BALLS5 %d\nstatic const struct { int16_t x; uint8_t row; } spot5[BALLS5] = {%s};\n' % (len(ps), ','.join('{%d,%d}' % (x + sh, j) for x, j in ps))
# the letters
cs = chars(text); pics = {' ': (None, 18, 0)}; LH = 48
for ch in cs[1:]:
    f, c = surf(80, LH, 4); c.translate(16, 0); c.select_font_face(FONT, 0, 1); c.set_font_size(36); adv = c.text_extents(ch).x_advance; c.move_to(0, 34); c.text_path(ch); both(c, lin(8, 36, 'ffffff', '9affff', '1ab0ff'), '04041e', 7); a, x0 = trim(down(img(f), 4)); pics[ch] = (a, int(adv) + 4, x0 - 16)
o += cfont(out, 'abc5', cs, pics, LH) + carr('text5', text + ' ' * 40, cs); header(hdr, o)
