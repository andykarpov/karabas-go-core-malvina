#!/usr/bin/env python3
"""Part 2: the street the letters are cut from, the letters, the tape deck, its needles and figures.   mkart2.py text out.h dir"""
import sys, inspect
from kit import *
import o58_lora
txt, hdr, out = sys.argv[1:4]; text = open(txt).read().strip(); o = ''; X, Y = grid(); BAND = (0, 17, 34)
# the street goes round: a car and a tree are moved off the seam
src = inspect.getsource(o58_lora.street).replace("(1480, 'f0a81a', 'TAXI')", "(1410, 'f0a81a', 'TAXI')").replace('for x in (6, 470', 'for x in (52, 470').replace('(1130,', '(1110,'); ns = dict(vars(o58_lora)); exec(src, ns); st = down(img(ns['street']()))[8:192, :, :3]
ix, pal = clut(st, 256); save(out, 'street2', np.concatenate([ix, ix[:, :800]], 1)); save(out, 'spal2', pal32(pal)); view(st, out + '/../street2.png'); o += '#define BAND_H %d\n' % st.shape[0]
# the letters: holes in the dark band, a white rim
S = 4; HH = st.shape[0]; cs = chars(text); pics = {' ': (None, 78, 0)}; face = toy(200, 'Lato', 1)
for ch in cs[1:]:
    f, c = surf(260, HH, S); c.translate(16, 162); adv = face(c, ch); p = c.copy_path(); c.set_source_rgb(1, 1, 1); c.fill(); inn = down(img(f), S)[..., 3] / 255
    f, c = surf(260, HH, S); c.translate(16, 162); c.append_path(p); c.set_line_width(6); c.set_source_rgb(1, 1, 1); c.stroke(); rim = down(img(f), S)[..., 3] / 255
    f, c = surf(260, HH, S); c.translate(16, 162); c.append_path(p); c.set_line_width(16); c.set_source_rgb(1, 1, 1); c.stroke(); dk = down(img(f), S)[..., 3] / 255
    al = np.clip(1 - inn + rim, 0, 1); rgb = np.array(BAND) * (1 - rim)[..., None] + np.array([255, 250, 235]) * rim[..., None]; rgb = np.where((inn > .5)[..., None], np.array([255, 250, 235]), rgb); w = argb(np.dstack([rgb, al * 255]), 0).astype(int); w = np.where((w >> 12) == 0, 1, w); w = np.where((inn < .01) & (rim < .02), 0, w)
    x = np.nonzero(w.any(0))[0]; x0, x1 = x[0], x[-1] + 1; x1 += (x1 - x0) & 1; pics[ch] = (w[:, x0:x1].astype('>u2'), int(adv) + 12, int(x0) - 16)
o += cfont(out, 'panel2', cs, pics, HH) + carr('text2', text + ' ' * 9, cs)
# the deck
a = ramp((Y - 214) / (H - 214), ['001122', '1a1538', '2a1430', '100a18']); a[:216] = BAND; s, c = surf()
path(c, 'THE LYRA II', 400, 262, 50, 'DejaVu Serif'); both(c, lin(222, 264, 'fffbe0', 'ffd83a', 'c87808'), '3a1c00', 7); path(c, '™', 595, 242, 20); c.set_source_rgb(1, .85, .3); c.fill(); path(c, 'PART TV', 560, 288, 21); c.set_source_rgb(1, .85, .3); c.fill()
# the deck
rr(c, 24, 306, 752, 236, 10); c.set_source(lin(306, 542, '8c96a8', '4a5264', '2c3140', '1a1d28')); c.fill_preserve(); c.set_source_rgb(*hexc('b8c4d8')); c.set_line_width(2); c.stroke(); r = random.Random(1)
c.save(); rr(c, 24, 306, 752, 236, 10); c.clip()
for y in range(306, 542): c.set_source_rgba(1, 1, 1, .05 * r.random()); c.rectangle(24, y, 752, .6); c.fill()
c.restore()
for x in (48, 648): rr(c, x, 542, 104, 22, 4); c.set_source(lin(542, 564, '3a4050', '0a0c12')); c.fill()
for i, v in enumerate((.72, .5, .86)):
    x = 50 + i * 124; rr(c, x, 326, 108, 82, 6); c.set_source_rgb(.03, .03, .05); c.fill(); rr(c, x + 5, 331, 98, 72, 4); g = cairo.RadialGradient(x + 54, 402, 5, x + 54, 392, 90); g.add_color_stop_rgb(0, 1, .98, .75); g.add_color_stop_rgb(.55, 1, .78, .3); g.add_color_stop_rgb(1, .75, .35, .05); c.set_source(g); c.fill()
    for j in range(21):
        an = -2.35 + j / 20 * 1.56; rd = 58; l = 9 if j % 5 == 0 else 5; c.set_source_rgb(*((.8, .05, .05) if j > 14 else (.12, .08, .05))); c.set_line_width(1.8 if j % 5 == 0 else 1.1); c.move_to(x + 54 + rd * math.cos(an), 404 + rd * math.sin(an)); c.line_to(x + 54 + (rd + l) * math.cos(an), 404 + (rd + l) * math.sin(an)); c.stroke()
    path(c, 'VU', x + 54, 384, 11); c.set_source_rgb(.2, .1, .05); c.fill()
    rr(c, x + 14, 414, 80, 15, 4); c.set_source_rgb(.05, .06, .09); c.fill(); path(c, ('L', 'R', 'MIX')[i], x + 54, 426, 11, 'Lato'); c.set_source_rgb(.6, .9, 1); c.fill()
def knob(x, y, r, an):
    for j in range(11): q = 2.4 + j / 10 * 4.6; c.set_source_rgb(.75, .9, 1); c.arc(x + (r + 8) * math.cos(q), y + (r + 8) * math.sin(q), 1.5, 0, 7); c.fill()
    c.arc(x + 3, y + 5, r + 2, 0, 7); c.set_source_rgba(0, 0, 0, .5); c.fill(); g = cairo.LinearGradient(x - r, y - r, x + r, y + r); g.add_color_stop_rgb(0, .92, .96, 1); g.add_color_stop_rgb(.5, .42, .5, .62); g.add_color_stop_rgb(1, .16, .19, .27); c.set_source(g); c.arc(x, y, r, 0, 7); c.fill()
    g = cairo.LinearGradient(x + r, y + r, x - r, y - r); g.add_color_stop_rgb(0, .75, .82, .92); g.add_color_stop_rgb(1, .3, .36, .48); c.set_source(g); c.arc(x, y, r * .8, 0, 7); c.fill(); c.set_source_rgb(.2, .95, 1); c.set_line_width(3); c.move_to(x + r * .35 * math.cos(an), y + r * .35 * math.sin(an)); c.line_to(x + r * .75 * math.cos(an), y + r * .75 * math.sin(an)); c.stroke()
knob(100, 486, 36, -.9); [knob(x, 486, 21, an) for x, an in ((208, -2.2), (284, -1), (360, .2))]
rr(c, 442, 326, 316, 92, 5); c.set_source_rgb(.01, .05, .04); c.fill_preserve(); c.set_source_rgb(*hexc('8a96aa')); c.set_line_width(2); c.stroke(); 
def seg(x, y, h, n):
    w = h * .52; t = h * .085; P = {'a': (0, 0, w, 0), 'b': (w, 0, w, h / 2), 'c': (w, h / 2, w, h), 'd': (0, h, w, h), 'e': (0, h / 2, 0, h), 'f': (0, 0, 0, h / 2), 'g': (0, h / 2, w, h / 2)}; on = ['abcdef', 'bc', 'abged', 'abgcd', 'fgbc', 'afgcd', 'afgedc', 'abc', 'abcdefg', 'abcdfg'][n]
    for z, (x0, y0, x1, y1) in P.items():
        dx, dy = (t * .75, 0) if y0 == y1 else (0, t * .75); e.set_line_width(t * 1.5); e.set_line_cap(cairo.LINE_CAP_ROUND); e.set_source_rgba(.25, 1, .55, 1 if z in on else .07); e.move_to(x + x0 + dx - .06 * y0 + 8, y + y0 + dy); e.line_to(x + x1 - dx - .06 * y1 + 8, y + y1 - dy); e.stroke()
rr(c, 446, 430, 48, 24, 4); c.set_source_rgb(.18, .02, .06); c.fill(); path(c, 'IR SENSOR', 552, 448, 15, 'Lato'); c.set_source_rgb(.7, .9, 1); c.fill()
rr(c, 442, 464, 316, 42, 4); c.set_source(lin(464, 506, '4a0510', '1c0206')); c.fill(); path(c, 'DAT', 492, 497, 33); c.set_source_rgb(1, .25, .25); c.fill(); path(c, 'DIGITAL AUDIO TAPE', 648, 495, 17, 'Lato'); c.fill()
path(c, 'STAND BY', 690, 529, 15, 'Lato'); c.set_source_rgb(.7, .9, 1); c.fill()

big = seg; b = over(a, down(img(s))); face3 = b.copy()
def cell(x, y, w, h, draw):               # a piece of the green display with its light
    global e; f, e = surf(); draw(); v = down(img(f)); q = np.zeros((H, W, 3)) + [3, 13, 10]; return over(q, glow(v, 4, .9), v)[y:y + h, x:x + w]
o += '#define BIG2_W 48\n#define BIG2_H 80\n#define SMALL2_W 28\n#define SMALL2_H 46\n#define COLON2_W 20\n'
figs = [rgb565(cell(460, 334, 48, 80, lambda: big(462, 340, 64, n))) for n in range(10)] + [rgb565(cell(692, 364, 28, 46, lambda: big(690, 368, 36, n))) for n in range(10)]
def colon():
    for y in (358, 386): e.arc(563, y, 3.4, 0, 7); e.set_source_rgb(.25, 1, .55); e.fill()
figs += [rgb565(cell(553, 344, 20, 60, colon)), rgb565(cell(553, 344, 20, 60, lambda: 0))]; save(out, 'figs2', b''.join(x.tobytes() for x in figs))
f, e = surf(); rr(e, 738, 518, 18, 10, 3); e.set_source_rgb(1, .7, .1); e.fill(); v = down(img(f)); b = over(b, glow(v, 5, .9), v); save(out, 'deck2', rgb565(b)); view(b, out + '/../deck2.png')
# the needles: 4 bits of cover, 64 places
N = np.zeros((64 * 72, 98))
for i in range(64):
    f, c = surf(98, 72, 4); an = -2.35 + i / 63 * 1.56; c.set_line_cap(cairo.LINE_CAP_ROUND)
    for dx, dy, al, lw in ((3, 3, .22, 3), (0, 0, 1, 2)): c.move_to(49 + dx, 73 + dy); c.line_to(49 + dx + 62 * math.cos(an), 73 + dy + 62 * math.sin(an)); c.set_source_rgba(0, 0, 0, al); c.set_line_width(lw); c.stroke()
    N[i * 72:i * 72 + 72] = down(img(f), 4)[..., 3]
q = np.round(N / 17).astype(np.uint8); save(out, 'needle2', q[:, ::2] << 4 | q[:, 1::2]); header(hdr, o)
