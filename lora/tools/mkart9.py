#!/usr/bin/env python3
"""Part 9: the silk behind, the five cards with what moves in them, the letters and the little pictures of the parts.   mkart9.py text out.h dir"""
import sys
from kit import *
import cards9
txt, hdr, out = sys.argv[1:4]; text = ' '.join(l.strip() for l in open(txt).read().split('\n') if l.strip()); o = ''; CW, CH = 800, 410
# the silk: phases, the palette goes round; the picture goes round by 800
X, Y = grid(); q = X / W * 2 * math.pi; y = Y / H * 2 * math.pi
u = q + .9 * np.sin(y * .8 + np.sin(q) * .7) + .35 * np.sin(2 * q + y * 1.7); v = y * .9 + .8 * np.sin(q + 1.1 + .5 * np.sin(y)) + .3 * np.sin(3 * q - y)
t = .5 * np.sin(u) + .42 * np.sin(v * 1.3 + 1.4 * np.sin(u + .6)) + .22 * np.sin(2 * u + v * 1.6) + Y / H * .5; save(out, 'silk9', (np.floor(t * 150).astype(int) & 255).astype(np.uint8))
# the cards
boxes = []
for n in range(5):
    p = [argb(down(cards9.card(n, k))[:CH]) for k in range(cards9.POSES[n])]; d = np.zeros((CH, CW), bool)
    for a in p[1:]: d |= a != p[0]
    ys, xs = np.nonzero(d); x0, x1, y0, y1 = xs.min() & ~1, (xs.max() + 2) & ~1, ys.min(), ys.max() + 1; save(out, 'card9%d' % n, p[0]); save(out, 'pose9%d' % n, np.concatenate([a[y0:y1, x0:x1] for a in p])); boxes.append((x0, y0, x1 - x0, y1 - y0, len(p)))
o += '#define CARD9_H %d\nstatic const struct { int16_t x, y, w, h, n; } box9[5] = {%s};\n' % (CH, ','.join('{%d,%d,%d,%d,%d}' % b for b in boxes)); print('poses', boxes)
# the letters and the pictures
LH, BASE, TW, TH = 124, 88, 142, 108; tk = re.findall(r'\{\d\}|.', text); cs = [' '] + sorted(set(tk) - {' '}); pics = {' ': (None, 24, 0)}; sheet = np.asarray(Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'thumbs9.png')).convert('RGB')).astype(float)
for ch in cs[1:]:
    if len(ch) == 3:
        i = int(ch[1]) - 1; a = np.zeros((LH, TW + 8, 4)); f, c = surf(TW + 8, LH, 4); rr(c, 4, 8, TW, TH, 8); c.set_source_rgb(1, 1, 1); c.fill(); m = down(img(f), 4)[..., 3]; a[8:8 + TH, 4:4 + TW, :3] = sheet[:, TW * i:TW * (i + 1)]; a[..., 3] = m
        f, c = surf(TW + 8, LH, 4); rr(c, 4, 8, TW, TH, 8); c.set_source_rgb(.1, 0, .12); c.set_line_width(7); c.stroke_preserve(); c.set_source_rgb(1, .9, .6); c.set_line_width(3); c.stroke(); pics[ch] = (over(a, down(img(f), 4)), TW + 12, 0); continue
    f, c = surf(140, LH, 4); c.translate(20, 0); c.select_font_face(FONT, 0, 1); c.set_font_size(66); adv = c.text_extents(ch).x_advance; c.move_to(0, BASE); c.text_path(ch); both(c, lin(BASE - 50, BASE + 4, 'ffd0ff', 'ff3af0', 'a010d0', 'ffffff', 'e8e8ff'), '1a0020', 9); a, x0 = trim(down(img(f), 4)); pics[ch] = (a, int(adv) + 4, x0 - 20)
o += cfont(out, 'abc9', cs, pics, LH) + carr('text9', tk + [' '] * 34, cs) + '#define ABC9_H %d\n' % LH; header(hdr, o)
