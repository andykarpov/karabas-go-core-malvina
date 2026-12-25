#!/usr/bin/env python3
"""Part 6: the oscilloscope (the sketch's), its big knob in 96 places, the letters of light.   mkart6.py text out.h dir"""
import sys, inspect
from kit import *
import o58_lora
txt, hdr, out = sys.argv[1:4]; L = [l.strip() for l in open(txt).read().split('\n') if l.strip()]; o = ''
# the device of the sketch without its lines of text and without the knobs that turn
src = inspect.getsource(o58_lora.p6); a, b = src.index('m, k = surf()'), src.index('gls, d = surf()'); b0 = src.rindex('\n', 0, a + 1) if False else a
src = src[:a] + '\n    ' + src[src.index('m = img(m)', a):b].replace('m = img(m); ', '') + src[b:].replace('return over(b, img(s), v, glow(m, 8, 1.1), glow(m, 2, .8), m, img(gls))', 'return over(b, img(s), v, img(gls))')
BIG = [(104, 466), (300, 466), (496, 466), (692, 466), (680, 248)]; src = src.replace("knob(680, 248, 46, 2.6, 'c8202a')", "knob(680, 248, 44, 2.6, 'c8202a')"); ns = dict(vars(o58_lora)); exec(src, ns); p = np.asarray(ns['p6']().convert('RGB').resize((W, H), Image.BOX)).astype(float)
save(out, 'scope6', rgb565(p)); view(p, out + '/../scope6.png')
# the knob: its face with the line, 96 places; round it the key
K = 92; col = 'c8202a'; dd = hexc(col); N = 96; g = np.zeros((N * K, K), '>u2')
for i in range(N):
    f, c = surf(K, K, 4); x = y = K / 2; r = 44; an = 2.36 + i / (N - 1) * 4.7
    q = cairo.LinearGradient(x - r, y - r, x + r, y + r); q.add_color_stop_rgb(0, *[min(1, v * .7 + .5) for v in dd]); q.add_color_stop_rgb(.45, *dd); q.add_color_stop_rgb(1, *[v * .4 for v in dd]); c.arc(x, y, r - 1, 0, 7); c.set_source(q); c.fill()
    for j in range(24): z = an + j * math.pi / 12; c.move_to(x + r * .84 * math.cos(z), y + r * .84 * math.sin(z)); c.line_to(x + r * .95 * math.cos(z), y + r * .95 * math.sin(z)); c.set_source_rgba(0, 0, 0, .28); c.set_line_width(3); c.stroke()
    q = cairo.LinearGradient(x + r, y + r, x - r, y - r); q.add_color_stop_rgb(0, *[min(1, v * .8 + .3) for v in dd]); q.add_color_stop_rgb(1, *[v * .6 for v in dd]); c.arc(x, y, r * .7, 0, 7); c.set_source(q); c.fill(); c.move_to(x + r * .2 * math.cos(an), y + r * .2 * math.sin(an)); c.line_to(x + r * .93 * math.cos(an), y + r * .93 * math.sin(an)); c.set_source_rgb(1, 1, 1); c.set_line_width(3.4); c.stroke()
    a = down(img(f), 4); w = rgb565(a[..., :3]).astype(int); w[w == 0xF81F] = 0xF81E; g[i * K:i * K + K] = np.where(a[..., 3] > 250, w, 0xF81F)
save(out, 'knob6', g); o += '#define KNOB6 %d\n#define KNOBS6 %d\n' % (K, N)
# the lamp: off and on
f, c = surf(32, 32, 4); c.arc(16, 16, 8, 0, 7); c.set_source_rgb(1, .3, .2); c.fill(); c.arc(13, 13, 2.6, 0, 7); c.set_source_rgb(1, .95, .9); c.fill(); v = down(img(f), 4); save(out, 'led6', argb(over(glow(v, 5, 1.3), v)))
cs = chars(''.join(L)); font(out, 'halo6', cs, toy(27, 'DejaVu Sans Mono', 1), 28, 12, 2.2, 1, soft=2.8); font(out, 'abc6', cs, toy(27, 'DejaVu Sans Mono', 1), 28, 12, .5, 1)       # the light around goes first, then the letters: no letter bites another
for i, t in enumerate(L): o += carr('text6%c' % 'abc'[i], t, cs)
header(hdr, o)
