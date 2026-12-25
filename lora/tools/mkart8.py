#!/usr/bin/env python3
"""Part 8: the sky that goes by, the floor with the four displays, the balls in all sizes, their shadows, the red letters.   mkart8.py text out.h dir"""
import sys
from kit import *
from o57_shick import stars
from o58_lora import MONO
txt, hdr, out = sys.argv[1:4]; text = ' '.join(l.strip() for l in open(txt).read().split('\n') if l.strip()); o = ''; SW, SH8 = 1600, 392
# the sky: goes round by 1600
X, Y = grid(SW, SH8); a = ramp(Y / SH8, ['04060f', '0a1430', '1a3260', '24407a']); n = 0; q = X / SW * 2 * math.pi; r = np.random.default_rng(3)
for k, amp in ((1, 1), (2, .8), (3, .6), (5, .4), (8, .25), (13, .15)):
    for _ in range(3): n = n + amp * np.sin(q * k * r.integers(1, 3) + r.random() * 6.3 + np.sin(Y / (90 / k ** .5) + r.random() * 6.3) * 1.6)
n = np.clip(n / 5 + .1, 0, 1); a = a + n[..., None] * [58, 26, 92] * (1 - .5 * Y / SH8)[..., None]
f, c = surf(SW, SH8, 2); rr_ = random.Random(3)
for _ in range(420):
    x, y, d = rr_.uniform(4, SW - 4), rr_.uniform(0, SH8 - 20), rr_.random(); c.set_source_rgba(.8 + .2 * rr_.random(), .88, 1, .25 + .75 * d * d); c.arc(x, y, .5 + 1.1 * d ** 4, 0, 7); c.fill()
    if d > .97: star4(c, x, y, 7, .7)
s = down(img(f)); a = over(a, glow(s, 3, .8), s); w = rgb565(a); save(out, 'sky8', np.concatenate([w, w[:, :800]], 1)); view(a, out + '/../sky8.png')
# the floor and the displays
X, Y = grid(); FY = SH8; d = np.clip((Y - FY) / (H - FY), 0, 1); a = np.array([26, 38, 74]) * (1 - d)[..., None] ** 1.6 + np.array([7, 9, 20]); a = a + (np.exp(-((X - 400) / 300) ** 2) * (1 - d) ** 3)[..., None] * [30, 40, 60]
f, c = surf(); [(c.set_source(lin(430, 478, '10241a', '04100a')), rr(c, 22 + i * 194, 424, 174, 48, 7), c.fill_preserve(), c.set_source_rgb(*hexc('2a5a44')), c.set_line_width(2), c.stroke()) for i in range(4)]; p = down(img(f)); a = over(a, p)
f, c = surf()
for i, t in enumerate(('DX=', 'DY=', 'PX=', 'PY=')): c.select_font_face(MONO, 0, 1); c.set_font_size(34); c.move_to(22 + i * 194 + 36, 460); c.text_path(t); c.set_source_rgb(.3, 1, .45); c.fill(); adv = c.text_extents('0').x_advance
e = down(img(f)); a = over(a, glow(e, 6, .9), e); save(out, 'floor8', rgb565(a)[FY:]); view(a, out + '/../floor8.png')
DW, DH = 24, 40; DX = int(22 + 36 + adv * 3); fg = []
for v in range(16):
    f, c = surf(); c.select_font_face(MONO, 0, 1); c.set_font_size(34); c.move_to(DX, 460); c.text_path('%X' % v); c.set_source_rgb(.3, 1, .45); c.fill(); e = down(img(f)); base = np.zeros((H, W, 3)) + over(np.zeros((H, W, 3)), p)[448, 190]; g = over(over(np.zeros((H, W, 3)), p), glow(e, 6, .9), e); fg.append(rgb565(g[428:428 + DH, DX - 2:DX - 2 + DW]))
save(out, 'hex8', b''.join(x.tobytes() for x in fg)); o += '#define FLOOR8 %d\n#define HEX8_W %d\n#define HEX8_H %d\n#define HEX8_X %d\n#define HEX8_ADV %d\n#define HEX8_Y 428\n' % (FY, DW, DH, DX - 2, round(adv))
# the balls: 26 sizes, 10 .. 35
at, body = [], b''
for r_ in range(10, 36):
    n = r_ * 2 + 2; f, c = surf(n, n, 6); ball(c, n / 2, n / 2, r_, 'ffc400'); g = argb(down(img(f), 6)); at += [n, len(body)]; body += g.tobytes()
save(out, 'gold8', body); o += 'static const uint32_t gold8_at[26][2] = {%s};\n#define GOLD8 %d\n' % (','.join('{%d,%d}' % tuple(at[i:i + 2]) for i in range(0, len(at), 2)), len(body))
at, body = [], b''
for r_ in range(10, 36):
    n = (int(r_ * 2.3) + 3) & ~1; h = int(r_ * .46) + 3 & ~1; f, c = surf(n, h, 4); c.translate(n / 2, h / 2); c.scale(1, .2); c.arc(0, 0, r_ * 1.15, 0, 7); c.set_source_rgb(0, 0, 0); c.fill(); q = down(img(f), 4)[..., 3] > 127; g = np.where(q, 0x9000, 0).astype('>u2'); at += [n | h << 8, len(body)]; body += g.tobytes()          # one strength for all: where two meet nothing shows
save(out, 'shade8', body); o += 'static const uint32_t shade8_at[26][2] = {%s};\n#define SHADE8 %d\n' % (','.join('{%d,%d}' % tuple(at[i:i + 2]) for i in range(0, len(at), 2)), len(body))
cs = chars(text); font(out, 'red8', cs, toy(40, FONT, 1, 1, .1), 32, 11, 3, 2, space=14); o += carr('text8', text + ' ' * 30, cs); header(hdr, o)
