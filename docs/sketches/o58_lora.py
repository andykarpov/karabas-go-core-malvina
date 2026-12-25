#!/usr/bin/env python3
"""О58: sketches of the nine parts of «The Lora» (a remake of The Lyra II Megademo, E.S.I. 1991), 800x600 each.
Nothing of the original's files is used: all is drawn here.   o58_lora.py <dir for the frames> <sheet.png> [parts, e.g. 1,4]"""
import math, random, sys, os
import cairo, numpy as np
from PIL import Image, ImageFilter
from o57_shick import W, H, S, FONT, surf, img, arr, grid, hexc, lin, ramp, glow, over, path, ball, stars, star4

MONO = 'DejaVu Sans Mono'
def blur(a, r): return np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r * S))).astype(float)
def noise(w, h, cell, seed, oct=5):
    r = np.random.default_rng(seed); o = np.zeros((h, w)); k = 1.0; t = 0
    for i in range(oct):
        n = r.random((max(2, int(h / cell) + 2), max(2, int(w / cell) + 2))); o += k * np.asarray(Image.fromarray((n * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)) / 255; t += k; k *= .5; cell = max(2, cell / 2)
    return o / t
def rr(c, x, y, w, h, r):
    c.new_sub_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
def both(c, fill, line, lw):
    q = c.copy_path(); c.set_source_rgb(*hexc(line)); c.set_line_width(lw); c.stroke(); c.append_path(q); c.set_source(fill) if not isinstance(fill, str) else c.set_source_rgb(*hexc(fill)); c.fill()
def left(c, t, x, y, size, font=FONT, bold=1):
    c.select_font_face(font, 0, bold); c.set_font_size(size); c.move_to(x, y); c.text_path(t); return c.text_extents(t).x_advance
def masked(pic, mask):   # an RGBA picture by a mask surface's alpha
    a = np.asarray(pic).copy(); a[..., 3] = (a[..., 3].astype(float) * np.asarray(mask)[..., 3] / 255).astype(np.uint8); return Image.fromarray(a, 'RGBA')

# the authors' letters of parts 1 and 7: squared, drawn by strokes on a grid of 0..2 x 0..2
GL = {'T': ['0,0 2,0', '1,0 1,2'], 'H': ['0,0 0,2', '2,0 2,2', '0,1 2,1'], 'E': ['2,0 0,0 0,2 2,2', '0,1 1.8,1'], 'L': ['0,0 0,2 2,2'], 'Y': ['0,0 0,.35 1,1.05 2,.35 2,0', '1,1.05 1,2'],
      'R': ['0,2 0,0 2,0 2,1 0,1', '1.1,1 2,2'], 'A': ['0,2 0,0 2,0 2,2', '0,1.1 2,1.1'], 'I': ['.4,0 1.6,0', '1,0 1,2', '.4,2 1.6,2'], 'M': ['0,2 0,0 .3,0 1,.9 1.7,0 2,0 2,2'], 'G': ['2,.35 2,0 0,0 0,2 2,2 2,1.1 1.1,1.1'],
      'D': ['0,0 1.5,0 2,.5 2,1.5 1.5,2 0,2 0,0'], 'O': ['0,0 2,0 2,2 0,2 0,0']}
def glyphs(c, t, x, y, w, h, gap):
    for ch in t:
        if ch != ' ':
            for st in GL[ch]:
                for i, p in enumerate(st.split()): a, b = map(float, p.split(',')); (c.line_to if i else c.move_to)(x + a * w / 2, y + b * h / 2)
                if st.split()[0] == st.split()[-1]: c.close_path()
        x += w + gap
    return x

def planet(cx, cy, r, tex, light=(-.75, -.35, .56), rim=None):
    X, Y = grid(); u, v = (X - cx) / r, (Y - cy) / r; d2 = u * u + v * v; z = np.sqrt(np.clip(1 - d2, 0, 1)); l = np.array(light) / np.linalg.norm(light)
    dif = np.clip(u * l[0] + v * l[1] + z * l[2], 0, 1); n = tex(np.arctan2(u, z + 1e-6), np.arcsin(np.clip(v, -1, 1)), u, v); a = np.zeros((H * S, W * S, 4)); a[..., :3] = n * (dif[..., None] ** .8 * 1.12 + .02)
    if rim: a[..., :3] += np.array(rim) * (((1 - z) ** 3) * (dif + .12))[..., None]
    a[..., 3] = np.clip((1 - np.sqrt(d2)) * r * S + .5, 0, 1) * 255; p = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGBA')
    if not rim: return p
    g = np.zeros((H * S, W * S, 4)); g[..., :3] = rim; dd = np.sqrt(d2) - 1; g[..., 3] = np.where(dd > 0, 150 * np.exp(-dd * 16), 0) * np.clip((u * l[0] + v * l[1]) + .55, 0, 1); return over(Image.fromarray(g.astype(np.uint8), 'RGBA'), p)

def p1():
    n1, n2 = noise(W * S, H * S, 420, 3), noise(W * S, H * S, 260, 8); X, Y = grid()
    a = np.zeros((H * S, W * S, 3)) + [3, 4, 14] + np.clip(n1 - .47, 0, 1)[..., None] * [330, 70, 420] + np.clip(n2 - .5, 0, 1)[..., None] * [20, 210, 330]; b = arr(a)
    s, c = surf(); stars(c, 420, 5, H, .8); stars(c, 60, 6, H, 1.5); [star4(c, x, y, r, .9) for x, y, r in [(92, 70, 12), (250, 40, 9), (330, 205, 13), (56, 160, 10), (455, 330, 10), (560, 300, 8), (770, 190, 11), (120, 565, 9)]]
    # the upper window: the text rises, silver letters full of sky
    def let(fn, st, edge, lw=15):
        m, k = surf(); k.set_line_join(cairo.LINE_JOIN_MITER); k.set_line_cap(cairo.LINE_CAP_SQUARE); k.set_miter_limit(1.5); fn(k); q = k.copy_path(); k.set_source_rgb(0, 0, 0); k.set_line_width(lw + 9); k.stroke()
        k.append_path(q); k.set_source_rgb(*hexc(edge)); k.set_line_width(lw + 5); k.stroke(); k.append_path(q); k.set_source(st); k.set_line_width(lw); k.stroke(); return img(m)
    def sil(y): return lin(y - 8, y + 72, 'f4fbff', '9fb6d8', '3a4a7a', '0e1338', 'dfe9ff', '7f92c0')
    t = [let(lambda k, y=y, tx=tx, x=x: glyphs(k, tx, x, y, 70, 60, 27), sil(y), 'e8f2ff') for tx, x, y in [('LYRA', 404, 20), ('II', 307, 118), ('MEGADEMO', 16, 216)]]
    m, k = surf(); r = random.Random(2)
    for _ in range(120): k.set_source_rgba(1, 1, 1, r.random()); k.arc(r.uniform(0, W), r.uniform(0, 300), .6 + r.random(), 0, 7); k.fill()
    top = over(*t); top = over(top, masked(img(m), top)); f = np.asarray(top).astype(float).copy(); yy = np.arange(H * S) / S; f[..., 3] *= (np.clip(yy / 26, 0, 1) * np.clip((298 - yy) / 24, 0, 1))[:, None]; top = Image.fromarray(f.astype(np.uint8), 'RGBA')
    gold = lambda y: lin(y - 8, y + 72, 'fff6c0', 'ffc832', 'a85a08', '4a1c02', 'ffe27a', 'c8780c'); grn = lin(500, 590, 'e8ffd8', '58e84a', '0c7a2a', '033a14', '9cff7a', '149a38')
    lg = over(let(lambda k: glyphs(k, 'THE', 18, 316, 74, 66, 24), gold(312), 'fff0b0'), let(lambda k: glyphs(k, 'LYRA', 18, 414, 74, 66, 24), gold(412), 'fff0b0'), let(lambda k: glyphs(k, 'II', 378, 512, 74, 66, 2), grn, 'd0ffc0'))
    big = noise(W * S, H * S, 130, 21, 6); cl = noise(W * S, H * S, 90, 5, 6)
    def earth(lo, la, u, v):
        L = np.clip((big - .5) * 16, 0, 1)[..., None]; sea = np.array([14, 70, 170]) + np.array([10, 60, 60]) * (1 - np.abs(v))[..., None]; land = np.array([60, 140, 50]) + (cl[..., None] - .5) * [220, 60, 40]
        w = np.clip((cl - .55) * 7, 0, 1)[..., None]; ice = np.clip((np.abs(v) - .84) * 12, 0, 1)[..., None]; q = sea * (1 - L) + land * L; q = q * (1 - w * .85) + 245 * w * .85; return q * (1 - ice) + 240 * ice
    def moon(lo, la, u, v): return (np.array([176, 190, 205]) * (.55 + .8 * cl[..., None]))
    def red(lo, la, u, v): return np.array([215, 70, 40]) * (.6 + .8 * cl[..., None]) + 18 * np.sin(v * 9 + 3 * cl)[..., None]
    return over(b, img(s), planet(612, 418, 50, moon), planet(700, 497, 100, earth, rim=(90, 170, 255)), planet(148, 524, 21, red), glow(lg, 11, .45), lg, glow(top, 9, .4), top)

def street():
    """the panorama the letters of part 2 are cut from: 1600 x 200 in points, drawn at S"""
    w = 1600; s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w * S, 210 * S); c = cairo.Context(s); c.scale(S, S); c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_source(lin(0, 150, '4ab8ff', 'c8ecff', 'fff2c8')); c.paint(); r = random.Random(9)
    for x in range(-40, 1600, 210):
        for k in range(5): c.set_source_rgba(1, 1, 1, .85); c.arc(x + 60 + k * 19, 34 + 7 * math.sin(k * 2.2), 12 + 6 * math.sin(k * 1.3 + 1), 0, 7); c.fill()
    walls = ['e8794a', 'f2c14e', '6ab7a8', 'd65a6a', '8a7fd0', 'e0a070', '5aa0d8', 'c9b458']
    for i in range(10):
        x = i * 162 - 10; c.rectangle(x, 34 + 16 * (i % 3), 158, 170); c.set_source(lin(30, 190, walls[i % 8], walls[i % 8], '5a3a3a')); c.fill()
        c.set_source_rgb(*hexc('7a2e22')); c.move_to(x - 6, 36 + 16 * (i % 3)); c.line_to(x + 12, 14 + 16 * (i % 3)); c.line_to(x + 146, 14 + 16 * (i % 3)); c.line_to(x + 164, 36 + 16 * (i % 3)); c.fill()
        for k in range(4):
            c.rectangle(x + 14 + 36 * k, 48 + 16 * (i % 3), 22, 28); c.set_source(lin(48, 90, 'fff6c8', 'ffc85a') if (i * 3 + k) % 3 else lin(48, 90, '7ac8ee', '2a5a8a')); c.fill_preserve(); c.set_source_rgb(1, 1, 1); c.set_line_width(2.5); c.stroke()
        c.rectangle(x + 8, 118, 142, 60); c.set_source(lin(118, 178, 'd8f4ff', '5a90b8')); c.fill(); c.set_source_rgb(*hexc('4a2a1a')); c.rectangle(x + 66, 122, 28, 58); c.fill()
        for k in range(9): c.set_source_rgb(*((.92, .12, .16) if k % 2 else (1, 1, 1))); c.move_to(x + 6 + 16 * k, 104); c.line_to(x + 22 + 16 * k, 104); c.line_to(x + 24 + 16.4 * k, 122); c.line_to(x + 4 + 16.4 * k, 122); c.fill()
        c.rectangle(x + 14, 86, 130, 17); c.set_source_rgb(*hexc('1a2450')); c.fill(); path(c, ['MONOPOLOWY', 'KSIEGARNIA', 'KAWIARNIA', 'RTV'][i % 4], x + 79, 99.5, 13.5); c.set_source_rgb(1, .95, .6); c.fill()
    c.rectangle(0, 176, w, 8); c.set_source_rgb(*hexc('b8b0a4')); c.fill(); c.rectangle(0, 184, w, 30); c.set_source_rgb(*hexc('3a3c48')); c.fill()
    for x in range(0, w, 60): c.rectangle(x, 196, 34, 4); c.set_source_rgb(1, .9, .5); c.fill()
    for x in (6, 470, 900, 1330):
        c.set_source_rgb(*hexc('6a4426')); c.rectangle(x + 22, 90, 9, 90); c.fill()
        for k in range(26): c.set_source_rgb(.1 + .1 * r.random(), .45 + .3 * r.random(), .12); c.arc(x + 26 + r.uniform(-34, 34), 62 + r.uniform(-34, 34), r.uniform(8, 15), 0, 7); c.fill()
    for x, col, t in ((300, 'd81e2c', 'Cola'), (720, '2a6ae0', 'E.S.I.'), (1130, 'd81e2c', 'Cola'), (1480, 'f0a81a', 'TAXI')):
        rr(c, x, 104, 128, 74, 7); c.set_source(lin(104, 178, 'ffffff', col, col)); c.fill(); path(c, t, x + 62, 154, 36, 'Lato', rot=-.12); c.set_source_rgb(1, 1, 1); c.fill()
        rr(c, x + 131, 122, 52, 56, 9); c.set_source(lin(120, 180, 'ffffff', col)); c.fill(); rr(c, x + 146, 128, 32, 24, 4); c.set_source_rgb(*hexc('9ae0ff')); c.fill()
        for q in (28, 100, 156): c.arc(x + q, 180, 14, 0, 7); c.set_source_rgb(.06, .06, .09); c.fill(); c.arc(x + q, 180, 6.5, 0, 7); c.set_source_rgb(.8, .82, .88); c.fill()
    return s

def p2():
    a = ramp(grid()[1] / H, ['0b1024', '1a1538', '2a1430', '100a18']); b = arr(a); st = street(); s, c = surf(); m, k = surf()
    for ch, x in zip('CODER', [68, 232, 396, 560, 724]): path(k, ch, x, 192, 205, sx=.98)
    q = k.copy_path(); k.new_path(); k.append_path(q); k.save(); k.clip(); k.set_source_surface(cairo.ImageSurface.create_for_data(st.get_data(), cairo.FORMAT_ARGB32, 1600 * S, 210 * S), 0, 0)
    k.identity_matrix(); k.set_source_surface(st, -250 * S, 16 * S); k.paint(); k.restore(); k.append_path(q); k.set_source_rgba(1, 1, 1, .9); k.set_line_width(2.6); k.stroke(); sh, d = surf(); d.append_path(q); d.set_source_rgb(0, 0, 0); d.set_line_width(12); d.stroke_preserve(); d.fill(); tx = img(m)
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
        an = -2.35 + v * 1.56; c.set_source_rgb(.1, .02, .02); c.set_line_width(2); c.move_to(x + 54, 403); c.line_to(x + 54 + 64 * math.cos(an), 403 + 64 * math.sin(an)); c.stroke(); path(c, 'VU', x + 54, 384, 11); c.set_source_rgb(.2, .1, .05); c.fill()
        rr(c, x + 14, 414, 80, 15, 4); c.set_source_rgb(.05, .06, .09); c.fill(); path(c, ('L', 'R', 'MIX')[i], x + 54, 426, 11, 'Lato'); c.set_source_rgb(.6, .9, 1); c.fill()
    def knob(x, y, r, an):
        for j in range(11): q = 2.4 + j / 10 * 4.6; c.set_source_rgb(.75, .9, 1); c.arc(x + (r + 8) * math.cos(q), y + (r + 8) * math.sin(q), 1.5, 0, 7); c.fill()
        c.arc(x + 3, y + 5, r + 2, 0, 7); c.set_source_rgba(0, 0, 0, .5); c.fill(); g = cairo.LinearGradient(x - r, y - r, x + r, y + r); g.add_color_stop_rgb(0, .92, .96, 1); g.add_color_stop_rgb(.5, .42, .5, .62); g.add_color_stop_rgb(1, .16, .19, .27); c.set_source(g); c.arc(x, y, r, 0, 7); c.fill()
        g = cairo.LinearGradient(x + r, y + r, x - r, y - r); g.add_color_stop_rgb(0, .75, .82, .92); g.add_color_stop_rgb(1, .3, .36, .48); c.set_source(g); c.arc(x, y, r * .8, 0, 7); c.fill(); c.set_source_rgb(.2, .95, 1); c.set_line_width(3); c.move_to(x + r * .35 * math.cos(an), y + r * .35 * math.sin(an)); c.line_to(x + r * .75 * math.cos(an), y + r * .75 * math.sin(an)); c.stroke()
    knob(100, 486, 36, -.9); [knob(x, 486, 21, an) for x, an in ((208, -2.2), (284, -1), (360, .2))]
    rr(c, 442, 326, 316, 92, 5); c.set_source_rgb(.01, .05, .04); c.fill_preserve(); c.set_source_rgb(*hexc('8a96aa')); c.set_line_width(2); c.stroke(); v, e = surf()
    def seg(x, y, h, n):
        w = h * .52; t = h * .085; P = {'a': (0, 0, w, 0), 'b': (w, 0, w, h / 2), 'c': (w, h / 2, w, h), 'd': (0, h, w, h), 'e': (0, h / 2, 0, h), 'f': (0, 0, 0, h / 2), 'g': (0, h / 2, w, h / 2)}; on = ['abcdef', 'bc', 'abged', 'abgcd', 'fgbc', 'afgcd', 'afgedc', 'abc', 'abcdefg', 'abcdfg'][n]
        for z, (x0, y0, x1, y1) in P.items():
            dx, dy = (t * .75, 0) if y0 == y1 else (0, t * .75); e.set_line_width(t * 1.5); e.set_line_cap(cairo.LINE_CAP_ROUND); e.set_source_rgba(.25, 1, .55, 1 if z in on else .07); e.move_to(x + x0 + dx - .13 * y0 + 8, y + y0 + dy); e.line_to(x + x1 - dx - .13 * y1 + 8, y + y1 - dy); e.stroke()
    for x, n in ((462, 0), (510, 3), (586, 4), (634, 9)): seg(x, 340, 64, n)
    for x, n in ((690, 2), (718, 7)): seg(x, 368, 36, n)
    for y in (358, 386): e.arc(563, y, 3.4, 0, 7); e.set_source_rgb(.25, 1, .55); e.fill()
    rr(c, 446, 430, 48, 24, 4); c.set_source_rgb(.18, .02, .06); c.fill(); path(c, 'IR SENSOR', 552, 448, 15, 'Lato'); c.set_source_rgb(.7, .9, 1); c.fill()
    rr(c, 442, 464, 316, 42, 4); c.set_source(lin(464, 506, '4a0510', '1c0206')); c.fill(); path(e, 'DAT', 492, 497, 33); e.set_source_rgb(1, .25, .25); e.fill(); path(e, 'DIGITAL AUDIO TAPE', 648, 495, 17, 'Lato'); e.fill()
    path(c, 'STAND BY', 690, 529, 15, 'Lato'); c.set_source_rgb(.7, .9, 1); c.fill(); rr(e, 738, 518, 18, 10, 3); e.set_source_rgb(1, .7, .1); e.fill(); v = img(v)
    return over(b, glow(img(sh), 9, .8), tx, img(s), glow(v, 6, .9), v)

def p3():
    X, Y = grid(); hz = 350; sky = ramp(Y / hz, ['040a30', '0c2a7a', '2a5cc8', '8a7ad0', 'ffa878']); a = np.where((Y < hz)[..., None], sky, 0.); g = np.exp(-((X - 400) ** 2 / 60000 + (Y - hz) ** 2 / 9000)) * (Y < hz); a += g[..., None] * [90, 60, 10]
    s, c = surf(); stars(c, 240, 12, 250, .9); [star4(c, x, y, r, .9) for x, y, r in [(100, 80, 11), (690, 60, 13), (610, 170, 9), (200, 190, 8)]]
    # the bottle: a body of revolution, leaning; shaded by its normals
    t0 = .34; cx, cy = 400, 352; u0, v0 = X - cx, Y - cy; al = -(u0 * math.sin(t0) - v0 * math.cos(t0)); ac = u0 * math.cos(t0) + v0 * math.sin(t0); q = -al   # q: up along the axis
    kn = [(-70, 0), (-69, 46), (-62, 54), (40, 54), (66, 46), (88, 27), (106, 18), (150, 15), (152, 19), (164, 19), (166, 15), (172, 15), (173, 0)]; R = np.interp(q, *zip(*kn), left=0, right=0); n = np.clip(ac / np.maximum(R, 1e-3), -1, 1); inn = (np.abs(ac) < R)
    zz = np.sqrt(np.clip(1 - n * n, 0, 1)); hl = np.exp(-((n + .55) / .1) ** 2) * .95 + np.exp(-((n - .72) / .06) ** 2) * .5; body = np.array([20, 120, 60]) * (.35 + .75 * zz[..., None]) + np.array([90, 200, 90]) * ((1 - zz) ** 2)[..., None]; body += np.array([60, 90, 20]) * np.clip(.4 - n, 0, 1)[..., None]
    lab = (q > -44) & (q < 24); pap = np.array([250, 226, 160]) * (.35 + .7 * np.clip(-.35 * n + .9 * zz, 0, 1))[..., None]; body = np.where(lab[..., None], pap, body); ed = lab & ((q < -40) | (q > 20)); body = np.where(ed[..., None], np.array([170, 30, 40]) * (.4 + .7 * zz)[..., None], body); cap = q > 152; body = np.where(cap[..., None], np.array([200, 150, 60]) * (.35 + .8 * zz)[..., None], body)
    body += hl[..., None] * 215 * np.where(lab, .25, 1)[..., None]; bt = np.zeros((H * S, W * S, 4)); bt[..., :3] = body; bt[..., 3] = np.clip((R - np.abs(ac)) * S + .5, 0, 1) * np.where(lab | cap, 255, 238) * (R > 0); bot = Image.fromarray(np.clip(bt, 0, 255).astype(np.uint8), 'RGBA')
    l, d = surf(); d.save(); d.translate(cx, cy); d.rotate(t0); d.save(); path(d, 'E.S.I.', 0, 18, 30, 'DejaVu Serif'); d.set_source_rgb(.45, .05, .1); d.fill(); d.restore(); d.restore()
    # the ring of letters
    m, k = surf(); tx = ' CONNECT WITH US '; n0 = 22
    for i, ch in enumerate(tx):
        an = -math.pi * .99 + i / (n0 - 5) * math.pi * 1.02; x, y = 400 + 178 * math.sin(an + math.pi / 2 - math.pi / 2 + math.pi * .0) , 0
        ph = -math.pi + (i + .5) / len(tx) * math.pi; x = 400 + 190 * math.cos(ph); y = 352 + 190 * math.sin(ph); path(k, ch, x, y, 54, 'Lato', rot=ph + math.pi / 2)
    both(k, lin(150, 350, 'ffffff', 'fff08a', 'ffb01a'), '5a2a00', 6); m = img(m); up = over(arr(a), img(s), glow(m, 9, .7), m, bot, img(l)); f = np.asarray(up).astype(float); out = f.copy(); y0 = hz * S; hh = (H - hz) * S; rng = np.random.default_rng(3)
    for i in range(hh):
        d_ = i / hh; src = int(y0 - 1 - i * 1.12 - 2 * S * math.sin(i / S / (2.2 + 9 * d_)) * (1 + 3 * d_)); src = max(0, min(y0 - 1, src)); dx = int(S * (1.2 + 9 * d_) * math.sin(i / S / (2 + 6 * d_) + 1)); w = .74 * (1 - d_) + .16
        out[y0 + i, :, :3] = np.roll(f[src], dx, 0)[:, :3] * [w * .55, w * .85, w * 1.05] + np.array([3, 16, 52]) * (1 - .5 * d_)
    gl = noise(W * S, hh, 60, 4, 5); yy = np.arange(hh)[:, None] / hh; gl = np.asarray(Image.fromarray((np.random.default_rng(7).random((90, 60)) * 255).astype(np.uint8)).resize((W * S, hh), Image.BICUBIC)).astype(float) / 255; gls = np.clip(gl - .74, 0, 1) * 4.2 * np.exp(-((np.arange(W * S)[None] / S - 400) / (120 + 260 * yy)) ** 2) * (1 - .6 * yy); out[y0:, :, :3] += gls[..., None] * np.array([120, 100, 80]) * .6
    out[..., 3] = 255; return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGBA')

def dancer(j, thick, sm=5):
    """a smooth silhouette: capsules of the limbs, blurred together, cut at a half"""
    s, c = surf()
    for a, b in thick:
        (x0, y0), (x1, y1) = j[a[0]], j[a[1]]; r0, r1 = b; n = 40
        for i in range(n + 1): t = i / n; c.arc(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r0 + (r1 - r0) * t, 0, 7); c.set_source_rgb(1, 1, 1); c.fill()
    a = np.asarray(img(s))[..., 3].astype(float); a = blur(np.dstack([a] * 3), sm)[..., 0]; return np.clip((a - 118) * .14 + .5, 0, 1)

def p4():
    X, Y = grid(); fl = 446; a = ramp(Y / fl, ['070414', '160a38', '34105a', '7a1a7a']) * (Y < fl)[..., None]; cone = lambda x0, x1, w, col: np.exp(-(((X - (x0 + (x1 - x0) * Y / fl)) / (10 + w * Y / fl)) ** 2))[..., None] * col * (1 - .55 * Y / fl)[..., None] * (Y < fl)[..., None]
    a = a + cone(120, 420, 90, np.array([20, 150, 210])) + cone(690, 380, 90, np.array([230, 40, 150])) + cone(400, 400, 70, np.array([140, 110, 40]))
    J = {'h': (410, 100), 'h2': (413, 108), 'n': (404, 134), 'sl': (378, 148), 'sr': (430, 144), 'el': (330, 186), 'wl': (366, 232), 'er': (474, 108), 'wr': (452, 54), 'fr': (458, 34), 'c': (404, 170), 'w': (400, 212), 'p': (398, 250), 'hl': (384, 264), 'hr': (414, 262), 'kl': (378, 350), 'al': (382, 430), 'tl': (362, 441), 'kr': (458, 332), 'ar': (474, 426), 'tr': (498, 441), 'f2': (392, 90), 'f3': (366, 98), 'f4': (350, 120), 'f5': (336, 128)}
    T = [(('h', 'h2'), (20, 18)), (('h', 'f2'), (20, 15)), (('f2', 'f3'), (10, 11)), (('f3', 'f4'), (11, 7)), (('f4', 'f5'), (7, 3)), (('h2', 'n'), (10, 10)), (('n', 'c'), (12, 23)), (('sl', 'sr'), (11, 11)), (('c', 'w'), (24, 17)), (('w', 'p'), (17, 27)), (('hl', 'hr'), (20, 20)), (('sl', 'el'), (11, 8)), (('el', 'wl'), (8, 6)), (('sr', 'er'), (11, 8)), (('er', 'wr'), (8, 6)), (('wr', 'fr'), (6, 4)),
         (('hl', 'kl'), (22, 13)), (('kl', 'al'), (13, 16)), (('al', 'tl'), (8, 6)), (('hr', 'kr'), (22, 13)), (('kr', 'ar'), (13, 16)), (('ar', 'tr'), (8, 6))]
    m = dancer(J, T); e = m - np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(9))).astype(float) / 255; e = np.clip(blur(np.dstack([e * 255] * 3), .7)[..., 0] / 255 * 1.5, 0, 1)
    side = np.clip((X - 330) / 160, 0, 1)[..., None]; rim = np.array([60, 230, 255]) * (1 - side) + np.array([255, 70, 190]) * side; fill = (np.array([18, 8, 44]) + 60 * np.clip((Y - 100) / 400, 0, 1)[..., None] * [.5, .1, .7]) * (.8 + .2 * (np.floor(Y / 3) % 2))[..., None]; M = m[..., None]
    fig = fill * M + rim * e[..., None]; gl = blur(rim * e[..., None], 9) * 1.5; a = a + gl; a = a * (1 - M) + fig * M
    tr = np.zeros_like(a)                    # the trail of the last poses
    for k, col in ((26, [60, 30, 150]), (52, [30, 20, 100])): sh = np.roll(e, -k * S, 1); tr += sh[..., None] * col
    a = a + tr * (1 - M) * 1.1; y0 = fl * S
    for i in range((H - fl) * S):
        d_ = i / ((H - fl) * S); a[y0 + i] = a[max(0, int(y0 - 1 - i * 1.25))] * .42 * (1 - d_) + np.array([26, 8, 44]) * (1 - .7 * d_)
    b = arr(a); s, c = surf()
    for x in range(-900, 1800, 90): c.move_to(400 + (x - 400) * .34, fl); c.line_to(x, H); c.set_source_rgba(.8, .3, 1, .22); c.set_line_width(1.1); c.stroke()
    for i in range(6): y = fl + 154 * (i / 6) ** 1.9; c.move_to(0, y); c.line_to(W, y); c.set_source_rgba(.8, .3, 1, .26); c.stroke()
    x = 14; m2, k = surf()
    for i, ch in enumerate('E THIS MEGADEMO TO'):
        y = 578 - {9: 62, 8: 5, 10: 5}.get(i, 0); k.select_font_face(FONT, 0, 1); k.set_font_size(58); adv = k.text_extents(ch).x_advance; path(k, ch, x, y, 58, mid=False, rot=0)
        x += adv + 4
    both(k, lin(536, 580, 'ffffff', 'a8f0ff', '2a9aff'), '08082a', 8); m2 = img(m2); return over(b, img(s), glow(m2, 8, .6), m2)

DOT = {'T': '111 010 010 010 010 010 010', 'H': '101 101 101 111 101 101 101', 'E': '111 100 100 110 100 100 111', 'L': '100 100 100 100 100 100 111', 'Y': '101 101 101 010 010 010 010', 'R': '110 101 101 110 101 101 101', 'A': '010 101 101 111 101 101 101', 'I': '1 1 1 1 1 1 1', ' ': '0 0 0 0 0 0 0'}
def p5():
    X, Y = grid(); x, y = (X - 400) / 1.35, (Y - 200); an = .5; u, v = x * math.cos(an) - y * math.sin(an), (x * math.sin(an) + y * math.cos(an)) * 1.75; d = np.sqrt(u * u + v * v); t = d / 270 - .12 + .055 * np.sin(np.arctan2(v, u) * 2 + d / 55) + .03 * np.sin(X / 47) + .03 * np.sin(Y / 31)
    cols = ['100a3a', '1a2ae0', 'c01ae0', 'ff2a5a', 'ff9a1a', 'fff27a', '4af07a', '1ad0e8', '2a4aff', '100a3a']; p = ramp((t * .8) % 1, cols); q = (((X % 12.5) - 6.25) ** 2 + ((Y % 12.5) - 6.25) ** 2) ** .5; p = p * np.clip(1.18 - (q / 7.4) ** 4, .16, 1.18)[..., None]; hi = np.exp(-((((X % 12.5) - 4.4) ** 2 + ((Y % 12.5) - 4.4) ** 2) / 4))[..., None] * 95; p = np.where((Y < 400)[..., None], p + hi, 0)
    r = p.copy(); hh = 200 * S
    for i in range(hh): r[400 * S + i] = blur_row(p[400 * S - 1 - i * 2 if i * 2 < 400 * S else 0], 9 * S) * .26 * (1 - i / hh) + [3, 3, 14]
    b = arr(r); s, c = surf(); x = 34
    for ch in 'THE LYRA II':
        g = DOT[ch].split(); w = len(g[0])
        for j, row in enumerate(g):
            for i, o in enumerate(row):
                if o == '1': xx = x + i * 23; yy = 422 + j * 20; w0 = 6 * math.sin(xx / 58 + j * .55); ball(c, xx + 5 * math.sin(j * .9 + xx / 120), yy + w0, 9.5, 'ffc81a')
        x += (w - 1) * 23 + (40 if ch != ' ' else 14)
    m, k = surf(); path(k, 'WE ARE HERE AGAIN.     ARE YOU WONDERING', 400, 588, 36); both(k, lin(560, 590, 'ffffff', '9affff', '1ab0ff'), '04041e', 9); m = img(m); s = img(s); return over(b, glow(s, 7, .5), s, glow(m, 6, .5), m)
def blur_row(row, r):
    k = np.ones(2 * r + 1) / (2 * r + 1); return np.stack([np.convolve(row[:, i], k, 'same') for i in range(3)], 1)

def p6():
    b = arr(ramp(grid()[1] / H, ['d8d4c4', 'c4c0b0', 'a8a494'])); s, c = surf(); rr(c, 6, 6, 788, 588, 14); c.set_source(lin(0, 600, 'eeeadc', 'd2cebe', 'b4b0a0')); c.fill_preserve(); c.set_source_rgb(*hexc('6a675c')); c.set_line_width(3); c.stroke()
    for x, y in ((571, 22), (782, 22), (571, 404), (782, 404)): c.arc(x, y, 6, 0, 7); c.set_source(lin(y - 6, y + 6, 'ffffff', '7a7a80')); c.fill(); c.move_to(x - 4, y - 3); c.line_to(x + 4, y + 3); c.set_source_rgb(.2, .2, .22); c.set_line_width(1.6); c.stroke()
    def knob(x, y, r, an, col, ticks=True):
        if ticks:
            for j in range(11): q = 2.36 + j / 10 * 4.7; c.move_to(x + (r + 7) * math.cos(q), y + (r + 7) * math.sin(q)); c.line_to(x + (r + 13) * math.cos(q), y + (r + 13) * math.sin(q)); c.set_source_rgb(.15, .15, .18); c.set_line_width(1.8); c.stroke()
        c.arc(x + 3, y + 6, r + 1, 0, 7); c.set_source_rgba(0, 0, 0, .35); c.fill(); d = hexc(col); g = cairo.LinearGradient(x - r, y - r, x + r, y + r); g.add_color_stop_rgb(0, *[min(1, v * .7 + .5) for v in d]); g.add_color_stop_rgb(.45, *d); g.add_color_stop_rgb(1, *[v * .4 for v in d])
        for j in range(24): c.arc(x + r * math.cos(j * math.pi / 12), y + r * math.sin(j * math.pi / 12), r * .1, 0, 7)
        c.set_source(g); c.fill(); c.arc(x, y, r, 0, 7); c.fill(); g = cairo.LinearGradient(x + r, y + r, x - r, y - r); g.add_color_stop_rgb(0, *[min(1, v * .8 + .3) for v in d]); g.add_color_stop_rgb(1, *[v * .6 for v in d]); c.arc(x, y, r * .7, 0, 7); c.set_source(g); c.fill(); c.move_to(x + r * .2 * math.cos(an), y + r * .2 * math.sin(an)); c.line_to(x + r * .95 * math.cos(an), y + r * .95 * math.sin(an)); c.set_source_rgb(1, 1, 1); c.set_line_width(3.4); c.stroke()
    def lab(t, x, y, z=12): path(c, t, x, y, z, 'Lato'); c.set_source_rgb(.16, .16, .2); c.fill()
    lab('POWER', 48, 34, 11); rr(c, 32, 40, 32, 16, 3); c.set_source(lin(40, 56, 'ff8a7a', 'c01010')); c.fill()
    for y, t, an in ((86, 'INTENS', -2.2), (160, 'FOCUS', -1.5), (234, 'ILLUM', .8), (308, 'TRACE', -.4)): knob(48, y + 14, 21, an, '50535e', False); lab(t, 48, y - 14, 11)
    rr(c, 88, 24, 470, 376, 16); c.set_source(lin(24, 400, '5a5c66', '24262e')); c.fill(); rr(c, 102, 38, 442, 348, 26); c.set_source_rgb(0, .05, .03); c.fill(); scr = (102, 38, 442, 348)
    v, e = surf(); rr(e, *scr, 26); e.clip(); g = cairo.RadialGradient(323, 200, 10, 323, 212, 300); g.add_color_stop_rgb(0, .02, .26, .13); g.add_color_stop_rgb(1, 0, .06, .035); e.set_source(g); e.paint(); e.set_line_width(1)
    for i in range(1, 10): x = 102 + i * 44.2; e.move_to(x, 38); e.line_to(x, 386); e.set_source_rgba(.2, .9, .45, .34); e.stroke()
    for i in range(1, 8): y = 38 + i * 43.5; e.move_to(102, y); e.line_to(544, y); e.stroke()
    for i in range(1, 50): e.move_to(102 + i * 8.84, 209); e.line_to(102 + i * 8.84, 215); e.move_to(320, 38 + i * 6.96); e.line_to(326, 38 + i * 6.96)
    e.stroke(); v = img(v); m, k = surf(); rr(k, *scr, 26); k.clip(); tx = 'THIS IS THE FOLLOWING '; t2 = 'PART OF THIS MEGADEMO '
    for sg, t in ((-1, tx), (1, t2)):
        pos = lambda x: 212 + sg * 128 * math.cos((x - 323) / 196 * math.pi * .82 + .3); L = [(112., pos(112))]
        for x in range(112, 536): k.line_to(x, pos(x))
        k.set_source_rgba(.3, 1, .5, .16); k.set_line_width(3); k.stroke(); ln = [0.]; xs = np.arange(120, 530, .5)
        for a_, b_ in zip(xs, xs[1:]): ln.append(ln[-1] + math.hypot(b_ - a_, pos(b_) - pos(a_)))
        for i, ch in enumerate(t): x = float(np.interp(ln[-1] * i / (len(t) - 1), ln, xs)); path(k, ch, x, pos(x) + 9, 27, 'DejaVu Sans Mono'); k.set_source_rgba(.62, 1, .7, 1); k.fill()
    m = img(m); gls, d = surf(); rr(d, *scr, 26); d.clip(); d.move_to(102, 38); d.line_to(390, 38); d.curve_to(270, 90, 170, 190, 102, 330); d.close_path(); d.set_source_rgba(1, 1, 1, .06); d.fill()
    cols = [['c03ae0', '3a5aff', 'f0d020'], ['e8e8ee', 'c03ae0', '20c8d8'], ['3a5aff', None, 'e8e8ee'], ['20c8d8', None, None], ['e03030', 'e8e8ee', 'led']]
    for j, rw in enumerate(cols):
        for i, col in enumerate(rw):
            x, y = 586 + i * 74, 36 + j * 25
            if col == 'led': c.arc(x + 15, y + 8, 8, 0, 7); c.set_source_rgb(1, .15, .12); c.fill(); c.arc(x + 12, y + 5, 2.6, 0, 7); c.set_source_rgb(1, .9, .9); c.fill()
            elif col: rr(c, x, y + 2, 30, 16, 3); c.set_source_rgba(0, 0, 0, .35); c.fill(); rr(c, x, y, 30, 16, 3); c.set_source(lin(y, y + 16, 'ffffff', col, col)); c.fill()
    knob(680, 248, 46, 2.6, 'c8202a'); lab('TIME / DIV', 680, 324)
    def bnc(x, y):
        c.arc(x, y, 17, 0, 7); g = cairo.LinearGradient(x - 17, y - 17, x + 17, y + 17); g.add_color_stop_rgb(0, 1, 1, 1); g.add_color_stop_rgb(1, .35, .37, .42); c.set_source(g); c.fill(); c.arc(x, y, 11, 0, 7); c.set_source_rgb(.1, .5, .55); c.fill(); c.arc(x, y, 7, 0, 7); c.set_source_rgb(.04, .05, .07); c.fill(); c.arc(x, y, 2.6, 0, 7); c.set_source_rgb(1, .85, .4); c.fill()
    for y, t in ((348, 'CAL'), (376, 'EXT')): rr(c, 586, y, 34, 18, 3); c.set_source(lin(y, y + 18, '8aa0ff', '2030b0')); c.fill(); lab(t, 640, y + 14, 11)
    bnc(738, 366)
    for i, (an, t) in enumerate(((-2.4, 'CH A'), (-.35, 'CH B'), (-1.57, 'X POS'), (3.14, 'Y POS'))): x = 104 + i * 196; knob(x, 466, 44, an, 'c8202a'); lab(t, x, 540, 13); bnc(x + 62, 556); [(rr(c, x - 84, y, 26, 14, 3), c.set_source(lin(y, y + 14, 'ffffff', '9a9aa4')), c.fill()) for y in (542, 564)]; lab('AC', x - 46, 554, 11); lab('DC', x - 46, 576, 11)
    return over(b, img(s), v, glow(m, 8, 1.1), glow(m, 2, .8), m, img(gls))

def p7():
    X, Y = grid(); b = arr(ramp(Y / H, ['06040e', '140a26', '06040e'])); cols = ['2a3aff', 'ff2a3a', 'ff3ae0', '2ae04a', '2ae8f0', 'fff02a', 'ffffff', 'fff02a', '2ae8f0', '2ae04a', 'ff3ae0', 'ff2a3a', '2a3aff']
    band = ramp(((X + Y * 1.0) / 420) % 1, cols); sat = .82 + .25 * np.sin((X + Y) / 420 * 12 * 2 * math.pi)[..., None]; r1 = np.clip(band * sat + 12, 0, 255); band2 = ramp(((X - Y * 1.0) / 380) % 1, cols); r2 = np.clip(band2 * (.82 + .25 * np.sin((X - Y) / 380 * 12 * 2 * math.pi)[..., None]) + 12, 0, 255)
    def st(fn, lw):
        m, k = surf(); k.set_line_join(cairo.LINE_JOIN_MITER); k.set_line_cap(cairo.LINE_CAP_BUTT); fn(k); k.set_source_rgb(1, 1, 1); k.set_line_width(lw); k.stroke(); return img(m)
    tl = {'T': ['-.25,0 2.25,0', '1,0 1,2.25'], 'H': ['0,-.25 0,2.25', '2,-.25 2,2.25', '0,1 2,1'], 'E': ['2.25,0 0,0 0,2 2.25,2', '0,1 1.6,1'], 'L': ['0,-.25 0,2 2.25,2'], 'Y': ['0,-.25 0,1 2,1 2,-.25', '1,1 1,2.25'], 'R': ['0,2.25 0,0 2,0 2,1 0,1', '2,1.7 2,2.25'], 'r': ['0,2.25 0,0 2,0 2,1 0,1', '.9,1 1.9,2.25'], 'A': ['0,2.25 0,0 2,0 2,2.25', '0,1 2,1'], 'I': ['0,-.25 0,2.25'], 'S': ['2.25,0 0,0 0,1 2,1 2,2 -.25,2'], 'P': ['0,2.25 0,0 2,0 2,1 0,1'], 'F': ['2.25,0 0,0 0,2.25', '0,1 1.6,1']}
    def big(t, x, y, w, h, gap):
        def f(k):
            xx = x
            for ch in t:
                if ch != ' ':
                    for q in tl[ch]:
                        for i, p in enumerate(q.split()): a_, b_ = map(float, p.split(',')); (k.line_to if i else k.move_to)(xx + a_ * w / 2, y + b_ * h / 2)
                xx += (w + gap) if ch != 'I' else gap * .82
        return f
    fs = [big('THE', 122, 54, 112, 112, 88), big('LYRA', 58, 252, 112, 112, 50), big('II', 704, 252, 112, 112, 72)]; o = [img(surf()[0])]; ins = [img(surf()[0])]
    for f in fs: ins.append(st(f, 34))
    ins = over(*ins); o = ins.copy()
    o.putalpha(ins.getchannel('A').filter(ImageFilter.MaxFilter(17))); red = np.zeros((H * S, W * S, 3)); red[...] = ramp(Y / 420, ['ff6a5a', 'e01020', '7a0414']); edge = Image.composite(arr(red), Image.new('RGBA', o.size), o.getchannel('A')); fill = Image.composite(arr(r1), Image.new('RGBA', o.size), ins.getchannel('A'))
    A = np.asarray(ins)[..., 3].astype(float); hi = np.clip(A - np.roll(A, (3 * S, 3 * S), (0, 1)), 0, 255); lo = np.clip(A - np.roll(A, (-3 * S, -3 * S), (0, 1)), 0, 255); bev = np.zeros((H * S, W * S, 4)); bev[..., :3] = np.where((hi > lo)[..., None], 255, 0); bev[..., 3] = np.maximum(hi * .6, lo * .45); bev = Image.fromarray(bev.astype(np.uint8), 'RGBA')
    sc = over(st(big('T', 40, 466, 100, 92, 0), 32), st(big('PArT IS', 232, 466, 100, 92, 56), 32)); sf = Image.composite(arr(r2), Image.new('RGBA', o.size), sc.getchannel('A')); s, c = surf(); path(c, '™', 742, 74, 58); c.set_source(lin(36, 80, 'fff02a', 'ff3ae0')); c.fill()
    rf = np.asarray(over(b, glow(sf, 12, .8), sf)).astype(float).copy(); res = over(b, glow(edge, 16, .55), edge, fill, bev, glow(sf, 12, .55), sf, img(s)); out = np.asarray(res).astype(float).copy(); y0 = 552 * S
    for i in range(48 * S): out[y0 + i, :, :3] = np.roll(rf[max(0, y0 - 1 - i * 2)], int(3 * S * math.sin(i / S / 3)), 0)[:, :3] * .42 * (1 - i / (48 * S)) + [6, 4, 14]
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGBA')

def p8():
    X, Y = grid(); a = ramp(Y / 420, ['04060f', '0a1430', '142a52', '0a1024']); a *= (Y < 420)[..., None]; fl = (Y >= 420); d = np.clip((Y - 420) / 180, 0, 1); a = np.where(fl[..., None], np.array([8, 12, 26]) * (1 - .4 * d)[..., None], a); b = arr(a); s, c = surf(); stars(c, 130, 3, 400, .8); P = []
    for i in range(17): t = i / 16; q = 2.55 + t * 3.5; P.append((400 + 258 * math.sin(q * 1.25 + .4), 196 + 148 * math.sin(q + .15), 14 + 24 * (.5 + .5 * math.cos(i * .72)), i))
    sh, k = surf()
    for x, y, r, i in P: k.save(); k.translate(x + 26, 392); k.scale(1, .2); k.arc(0, 0, r * 1.25, 0, 7); k.restore(); k.set_source_rgba(0, 0, 0, .55); k.fill()
    for x, y, r, i in sorted(P, key=lambda p: p[2]): ball(c, x, y, r, 'ffc400')
    e, d_ = surf()
    for i, t in enumerate(('DX=0A', 'DY=08', 'PX=00', 'PY=3A')): x = 22 + i * 194; rr(c, x, 420, 174, 48, 7); c.set_source(lin(420, 468, '10241a', '04100a')); c.fill_preserve(); c.set_source_rgb(*hexc('2a5a44')); c.set_line_width(2); c.stroke(); path(d_, t, x + 87, 456, 34, MONO); d_.set_source_rgb(.3, 1, .45); d_.fill()
    m, k = surf(); x = 18
    for ch in 'THEY ?    U CAN CHANGE THEIR FLY PUSHIN': k.select_font_face(FONT, 1, 1); k.set_font_size(42); adv = k.text_extents(ch).x_advance; y = 548 + 16 * math.sin(x / 150); k.save(); k.transform(cairo.Matrix(1, 0, -.18, 1, .18 * y, 0)); path(k, ch, x, y, 42, mid=False); k.restore(); x += adv + 1
    both(k, lin(510, 566, 'ffd0c0', 'ff3a2a', 'a00414'), '1a0004', 8); m, e, s = img(m), img(e), img(s); return over(b, glow(img(sh), 5), glow(s, 14, .25), s, glow(e, 7, 1), e, glow(m, 9, .55), m)

def p9():
    X, Y = grid(); a = ramp(Y / H, ['1a1030', '2a1a4c', '120a22']); n = noise(W * S, H * S, 300, 2); a = a + np.clip(n - .45, 0, 1)[..., None] * [160, 40, 190]; b = arr(a); s, c = surf(); rr(c, 22, 20, 756, 392, 22); c.set_source_rgba(0, 0, 0, .34); c.fill_preserve(); c.set_source_rgba(1, .85, .5, .6); c.set_line_width(2); c.stroke()
    ink = '2a1408'; skin = lin(60, 390, 'ffe0b8', 'f4b884', 'c87a4e')
    def shp(pts, fill, lw=3.4, close=True):
        c.move_to(*pts[0])
        for q in pts[1:]: c.curve_to(*q) if len(q) == 6 else c.line_to(*q)
        if close: c.close_path()
        p = c.copy_path()
        if fill is not None: c.set_source(fill) if not isinstance(fill, str) else c.set_source_rgb(*hexc(fill)); c.fill(); c.append_path(p)
        c.set_source_rgb(*hexc(ink)); c.set_line_width(lw); c.stroke()
    # the doctor: a long chin, a grin, a mirror on the headband
    shp([(292, 176), (330, 150, 348, 196, 318, 236), (300, 258, 288, 236, 286, 214)], skin); shp([(300, 190), (322, 178, 330, 204, 312, 222)], None, 2.4, False)
    shp([(150, 130), (156, 66, 262, 50, 290, 118), (300, 160, 296, 206, 286, 250), (272, 286, 256, 306, 250, 332), (240, 382, 176, 402, 146, 372), (124, 350, 142, 322, 172, 312), (160, 290, 156, 268, 158, 246), (138, 238, 128, 218, 134, 196), (140, 176, 150, 160, 150, 130)], skin)
    for k in range(9): x = 176 + k * 13; shp([(x - 9, 84), (x - 12, 58, x - 6, 40, x + 6 - 2 * k, 26 + 3 * abs(k - 4)), (x + 4, 46, x + 8, 60, x + 9, 84)], 'ff9a2e', 2.8)
    shp([(146, 128), (180, 98, 252, 92, 294, 116), (296, 142), (252, 120, 184, 126, 146, 154)], lin(96, 150, 'ffffff', '9ab8d8')); g = cairo.RadialGradient(118, 118, 2, 128, 130, 44); g.add_color_stop_rgb(0, 1, 1, 1); g.add_color_stop_rgb(.6, .62, .78, .92); g.add_color_stop_rgb(1, .25, .34, .5)
    c.save(); c.translate(132, 132); c.scale(.72, 1); c.arc(0, 0, 42, 0, 7); c.restore(); p = c.copy_path(); c.set_source(g); c.fill(); c.append_path(p); c.set_source_rgb(*hexc(ink)); c.set_line_width(3.4); c.stroke(); c.arc(132, 132, 7, 0, 7); c.set_source_rgb(.08, .06, .1); c.fill()
    for x, y, r in ((172, 178, 15), (232, 176, 21)): c.arc(x, y, r, 0, 7); c.set_source_rgb(1, 1, 1); c.fill_preserve(); c.set_source_rgb(*hexc(ink)); c.set_line_width(3.2); c.stroke(); c.arc(x - 3, y + 2, r * .46, 0, 7); c.set_source_rgb(.15, .4, .65); c.fill(); c.arc(x - 3, y + 2, r * .22, 0, 7); c.set_source_rgb(0, 0, 0); c.fill(); c.arc(x - 6, y - 2, r * .13, 0, 7); c.set_source_rgb(1, 1, 1); c.fill()
    shp([(206, 156), (222, 142, 252, 144, 262, 160)], None, 7, False); shp([(154, 164), (164, 152, 180, 152, 190, 162)], None, 7, False); shp([(196, 186), (176, 214, 146, 220, 146, 238), (150, 256, 184, 254, 206, 240)], skin); shp([(160, 272), (196, 272, 240, 252, 262, 236), (262, 262, 236, 292, 200, 296), (180, 298, 164, 288, 160, 272)], '7a1420')
    c.save(); c.move_to(163, 273); c.curve_to(196, 273, 240, 254, 260, 240); c.curve_to(258, 262, 232, 284, 200, 288); c.curve_to(182, 290, 168, 284, 163, 273); c.clip_preserve(); c.set_source_rgb(1, 1, .95); c.fill()
    for k in range(9): c.move_to(170 + k * 12, 240); c.line_to(168 + k * 11, 300); c.set_source_rgb(*hexc(ink)); c.set_line_width(2); c.stroke()
    c.move_to(160, 284); c.line_to(262, 252); c.stroke(); c.restore(); shp([(172, 352), (184, 342, 196, 344, 202, 354)], None, 2.6, False); shp([(262, 200), (268, 214, 266, 232, 262, 240)], None, 2.6, False)
    path(c, 'KAZ', 562, 110, 74, 'DejaVu Serif', sx=.8); both(c, lin(56, 110, 'fffbe0', 'ffd040', 'c87010'), '2a1000', 8)
    for i, t in enumerate(('Kazimierz Bielacki', 'ul. Chrobrego 43/6', '87-100 Toruń', 'Poland')): path(c, t, 562, 168 + i * 52, 34, 'Lato'); c.set_source_rgb(1, .97, .92); c.fill()
    # the line: letters and little pictures of the parts
    m, k = surf(); x = 14
    for t in ('KAZ -', 0, ',', 1, ',', 'ALL'):
        if isinstance(t, str): x += left(k, t, x, 530, 70) + 10
        else: PIC.append((t, x + 4, 446)); x += 158
    both(k, lin(478, 534, 'ffd0ff', 'ff3af0', 'a010d0', 'ffffff', 'e8e8ff'), '1a0020', 9); m = img(m); r = over(b, img(s), glow(m, 9, .5), m)
    for t, x, y in PIC:
        th = TH[t].resize((142 * S, 108 * S), Image.LANCZOS); mm, kk = surf(); rr(kk, x, y, 142, 108, 8); kk.set_source_rgb(1, 1, 1); kk.fill(); lay = Image.new('RGBA', r.size); lay.paste(th, (int(x * S), int(y * S))); r = over(r, masked(lay, img(mm))); f, kk = surf(); rr(kk, x, y, 142, 108, 8); kk.set_source_rgb(1, .9, .6); kk.set_line_width(3); kk.stroke(); r = over(r, img(f))
    PIC.clear(); return r
PIC = []; TH = {}

if __name__ == '__main__':
    out, sheet = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True); only = [int(x) for x in sys.argv[3].split(',')] if len(sys.argv) > 3 else range(1, 10); fs = [p1, p2, p3, p4, p5, p6, p7, p8, p9]
    if 9 in only: TH.update({0: p3(), 1: p4()})
    for i in only: fs[i - 1]().convert('RGB').resize((W, H), Image.LANCZOS).save('%s/lora%d.png' % (out, i)); print('part', i, flush=True)
    have = [i for i in range(1, 10) if os.path.exists('%s/lora%d.png' % (out, i))]; n = (len(have) + 1) // 2; s = Image.new('RGB', (2 * W + 30, n * H + 10 * n + 10), (24, 24, 28))
    for k, i in enumerate(have): s.paste(Image.open('%s/lora%d.png' % (out, i)), (10 + k % 2 * (W + 10), 10 + k // 2 * (H + 10)))
    s.save(sheet)
