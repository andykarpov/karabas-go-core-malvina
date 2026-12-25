#!/usr/bin/env python3
"""Part 2's picture and letters -> art/part2.c. The picture is 800x600 of 16 "glasses", never drawn again: each says how much
of the bar behind, of the bar in the glass and of white it shows; the colours of each line come from the program.
mkart2.py text.txt out.c [look.png]"""
import math, sys, cairo, numpy as np
from PIL import Image, ImageFilter
W, H, S, P = 800, 600, 3, 400
def cover(draw, w=W, h=H):
    s = cairo.ImageSurface(cairo.FORMAT_A8, w * S, h * S); c = cairo.Context(s); c.scale(S, S); draw(c); s.flush()
    return (np.ndarray((h * S, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :w * S].astype(float) / 255).reshape(h, S, w, S).mean((1, 3))
def blur(a, r): return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(float) / 255
BOX = (164, 480, 472, 88); IN = (172, 488, 456, 72)
def emblem(c, grow=0):
    c.set_line_join(cairo.LINE_JOIN_MITER); c.set_line_width(26 + 2 * grow); c.arc(400, 232, 158, 0, 7); c.stroke()
    q = [(452, 40), (330, 220), (398, 226), (292, 330), (352, 330), (268, 470), (470, 282), (404, 276), (520, 172), (438, 166)]
    c.move_to(*q[0]); [c.line_to(*p) for p in q[1:]]; c.close_path(); c.fill_preserve(); c.set_line_width(max(.01, 2 * grow)); c.stroke()
def box(c, g=0):
    c.rectangle(BOX[0] - g, BOX[1] - g, BOX[2] + 2 * g, BOX[3] + 2 * g); c.rectangle(IN[0] + g, IN[1] + g, IN[2] - 2 * g, IN[3] - 2 * g); c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD); c.fill()
def hole(c): c.rectangle(*IN); c.fill()
both = lambda g: np.clip(cover(lambda c: emblem(c, g)) + cover(lambda c: (c.set_fill_rule(cairo.FILL_RULE_WINDING), box(c, g))), 0, 1)
full = both(0); outer = both(3.5); inner = np.clip(cover(lambda c: emblem(c, -2.2)) if False else blur(full, 1.6) * 2 - 1.12, 0, 1) * full
a = np.ones((H, W)); a *= 1 - .8 * np.roll(blur(outer, 10), (5, 3), (0, 1)); a = np.where(cover(hole) > .5, a * .13, a); a *= 1 - outer
gy, gx = np.gradient(blur(full, 5)); light = np.clip((gx * .6 + gy * .8) * 9, -1, 1)
w = full - inner; b = inner * (1 - .55 * np.clip(-light, 0, 1)); hl = inner * .62 * np.clip(light, 0, 1); b -= hl * .9; w = w + hl
SET = [(1, 0, 0), (.86, 0, 0), (.7, 0, 0), (.52, 0, 0), (.34, 0, 0), (.13, 0, 0), (0, 0, 0), (0, 1, 0), (0, .78, 0), (0, .58, 0), (0, .32, 0), (0, .78, .2), (0, .55, .42), (0, .3, .68), (0, .05, .95), (0, 0, .5)]
bay = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])[np.arange(H)[:, None] % 4, np.arange(W)[None] % 4] / 16 - .47
a = np.where((outer < .02) & (a > .15) & (a < .985), a + bay * .16, a)      # the shadow has five steps: dots between them
v = np.stack([a, np.clip(b, 0, 1), np.clip(w, 0, 1)], -1); d = np.stack([((v - s) ** 2).sum(-1) for s in map(np.array, SET)], -1); pic = d.argmin(-1).astype(np.uint8) + 1
def rle(row):
    o = []; i = 0
    while i < len(row):
        j = i
        while j < len(row) and row[j] == row[i] and j - i < 255: j += 1
        o += [j - i, int(row[i])]; i = j
    return o
# ---------------------------------------------------------------- the bars: tubes, round every P lines
HUE = ['ff2e6a', 'ffc21a', '1ad0ff', '7a3cff', '2ee86a', 'ff7a1a', 'ff4ad8', '3a6aff']; bar = np.zeros((P, 3))
for k in range(24):
    col = np.array([int(HUE[k * 5 % 8][i:i + 2], 16) for i in (0, 2, 4)], float); h = 13 + 9 * abs(math.sin(k * 2.3)) - (k % 3 == 1) * 5; y = k * P / 24 + 5 * math.sin(k * 1.9)
    for l in range(P):
        q = (l - y + P / 2) % P - P / 2; m = 1 - (q / h) ** 2
        if m > .02: bar[l] = np.clip(col * m ** 1.1 + 200 * max(0, m - .8) * 5 * .75, 0, 255)
# ---------------------------------------------------------------- the letters
GH, SIZE, BASE, PAD, CELL = 36, 27, 27, 3, 19.3      # 2 pixels a frame: 6.25 cells a second, as there
t = [l.rstrip('\n') for l in open(sys.argv[1]) if l[:1] == 'Y']; line = t[0][2:]
say = [(int(l[0]), l[2:].rstrip('\n')) for l in open(sys.argv[1].replace('part2', 'loader')) if l[0] != '#']; chars = sorted(set(line + ''.join(s for _, s in say)) - {' '}); font = []
for ch in chars:
    m = {}
    def g(c, o):
        c.select_font_face('Lato Black', 0, 1); c.set_font_size(SIZE); m['a'] = c.text_extents(ch).x_advance; c.move_to(PAD, BASE); c.text_path(ch); c.set_line_join(cairo.LINE_JOIN_ROUND)
        if o: c.set_line_width(4); c.stroke_preserve()
        c.fill()
    o = cover(lambda c: g(c, 1), 48, GH); f = cover(lambda c: g(c, 0), 48, GH); adv = m['a']; w = (round(adv) + 2 * PAD + 1) & ~1
    q = np.where(o > .07, np.maximum(1, np.round(o * 7)), 0); q = np.where(f > .05, 8 + np.round(f * 7), q)[:, :w].astype(int); font.append((adv, w, q))
def place(s):                                            # phrases at the original's cells, spread evenly to their last letter
    ph = []; o = []; x = 0
    for k, ch in enumerate(s):
        if ch == ' ': continue
        if not ph or k > ph[-1][-1][0] + 3: ph.append([])
        ph[-1].append((k, chars.index(ch)))
    for p in ph:
        n = p[-1][0] - p[0][0]; gaps = sum(b[0] - a[0] - 1 for a, b in zip(p, p[1:])); nat = sum(font[g][0] for _, g in p[:-1]); x = max(p[0][0] * CELL, x + 30 if o else 0)
        more = n * CELL - nat - 9 * gaps; sp = min(1.3, max(-.3, more / max(1, n))); wide = 9 + min(6, max(0, (more - sp * n) / max(1, gaps)))
        for (k, g), nx in zip(p, p[1:] + [None]):
            o.append((round(x), g)); x += font[g][0] + sp
            if nx: x += (nx[0] - k - 1) * wide
    return o, round(x)
out = ['/* made by tools/mkart2.py: do not edit */', '#include "part2.h"']
def arr(t, n, v, k=40): out.append('const %s %s[%d] = {' % (t, n, len(v))); out.extend(','.join(map(str, v[i:i + k])) + ',' for i in range(0, len(v), k)); out.append('};')
data, at = [], []
for r in pic: at.append(len(data)); data += rle(r)
arr('uint32_t', 'p2_row', at); arr('uint8_t', 'p2_pic', data); arr('uint32_t', 'p2_bar', [int(r[0]) << 16 | int(r[1]) << 8 | int(r[2]) for r in bar], 16)
out.append('const uint8_t p2_glass[16][3] = { %s };' % ', '.join('{%d,%d,%d}' % tuple(round(x * 255) for x in s) for s in SET))
gd, go = [], []
for _, w, q in font: go.append(len(gd)); gd += [int(r[i]) << 4 | int(r[i + 1]) for r in q for i in range(0, w, 2)]
arr('uint32_t', 'p2_gofs', go); arr('uint8_t', 'p2_gw', [f[1] for f in font]); arr('uint8_t', 'p2_glyph', gd)
ln, end = place(line); LOOP = round(max(end + IN[2], (len(line) + 20) * CELL)) & ~1
for n, p in [('line', ln)] + [('say%d' % i, place(s)[0]) for i, (_, s) in enumerate(say)]: out.append('const letter2_t p2_%s[%d] = {' % (n, len(p) + 1)); out.extend(' '.join('{%d,%d},' % q for q in p[i:i + 12]) for i in range(0, len(p), 12)); out.append('{0xFFFF,0} };')
out.append('const say_t p2_say[%d] = { %s, {0,0,0} };' % (len(say) + 1, ', '.join('{%d,%d,p2_say%d}' % (k, place(s)[1], i) for i, (k, s) in enumerate(say))))
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
open(sys.argv[2].replace('part2.c', 'part2_at.h'), 'w').write('/* made by tools/mkart2.py */\n#define LINE_PX %d\n#define BARS %d\n#define IN_X %d\n#define IN_Y %d\n#define IN_W %d\n#define IN_H %d\n#define GH2 %d\n' % (LOOP, P, *IN, GH))
print('picture %d bytes, letters %d of %d bytes, line %d of %d px' % (len(data), len(font), len(gd), end, LOOP))
if len(sys.argv) > 3:
    s = np.array(SET)[pic - 1]; y = np.arange(H); c = bar[y % P][:, None] * s[..., :1] + bar[(y + 190) % P][:, None] * s[..., 1:2] + 255 * s[..., 2:]; Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).save(sys.argv[3])
