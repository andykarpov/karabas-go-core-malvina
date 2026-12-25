#!/usr/bin/env python3
"""О57: sketches of the eight parts of «Shick Megademo» (a remake of Shock Megademo, E.S.I. 1992), 800x600 each.
Nothing of the original's files is used: all is drawn here.   o57_shick.py <dir for the frames> <sheet.png>"""
import math, random, sys, os
import cairo, numpy as np
from PIL import Image, ImageFilter
W, H, S = 800, 600, 2
FONT = 'Lato Black'

def surf(w=W, h=H):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w * S, h * S); c = cairo.Context(s); c.scale(S, S); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND); return s, c
def img(s):
    a = np.ndarray((s.get_height(), s.get_width(), 4), np.uint8, bytes(s.get_data())).astype(np.float32)
    al = np.maximum(a[..., 3:], 1) / 255; return Image.fromarray(np.dstack([np.clip(a[..., 2::-1] / al, 0, 255), a[..., 3]]).astype(np.uint8), 'RGBA')
def arr(a): return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
def grid(): return np.meshgrid((np.arange(W * S) + .5) / S, (np.arange(H * S) + .5) / S)
def hexc(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))
def lin(y0, y1, *st):
    g = cairo.LinearGradient(0, y0, 0, y1)
    for i, c in enumerate(st): g.add_color_stop_rgb(i / (len(st) - 1), *hexc(c))
    return g
def ramp(t, st):
    t = np.clip(t, 0, 1) * (len(st) - 1); i = np.minimum(t.astype(int), len(st) - 2); f = (t - i)[..., None]
    p = np.array([[int(c[k:k + 2], 16) for k in (0, 2, 4)] for c in st], float); return p[i] * (1 - f) + p[i + 1] * f
def glow(im, r, k=1.0):
    g = im.filter(ImageFilter.GaussianBlur(r * S)); a = np.asarray(g).astype(float); a[..., 3] = np.clip(a[..., 3] * k, 0, 255); return Image.fromarray(a.astype(np.uint8), 'RGBA')
def over(b, *l):
    for i in l: b = Image.alpha_composite(b, i)
    return b
def path(c, t, x, y, size, font=FONT, rot=0, sx=1, sy=1, mid=True):
    c.save(); c.select_font_face(font, 0, 1); c.set_font_size(size); e = c.text_extents(t); c.translate(x, y); c.rotate(rot); c.scale(sx, sy)
    c.move_to(-e.x_bearing - e.width / 2 if mid else 0, 0); c.text_path(t); c.restore(); return e.x_advance
def ball(c, x, y, r, col):
    g = cairo.RadialGradient(x - r * .35, y - r * .4, r * .05, x, y, r); b = hexc(col)
    g.add_color_stop_rgb(0, 1, 1, 1); g.add_color_stop_rgb(.3, *[min(1, v * 1.15 + .1) for v in b]); g.add_color_stop_rgb(.75, *[v * .7 for v in b]); g.add_color_stop_rgb(1, *[v * .25 for v in b])
    c.set_source(g); c.arc(x, y, r, 0, 7); c.fill()
def stars(c, n, seed, y1=H, big=1.0):
    r = random.Random(seed)
    for _ in range(n):
        d = r.random(); c.set_source_rgba(.75 + .25 * r.random(), .85, 1, .25 + .75 * d); c.arc(r.uniform(0, W), r.uniform(0, y1), (.5 + 1.1 * d * d) * big, 0, 7); c.fill()
def star4(c, x, y, r, a=1):
    c.set_source_rgba(1, 1, 1, a); c.move_to(x, y - r)
    for k in range(1, 9): q = r if k % 2 == 0 else r * .16; c.line_to(x + q * math.sin(k * math.pi / 4), y - q * math.cos(k * math.pi / 4))
    c.fill()

def p1():
    X, Y = grid(); b = arr(ramp(Y / H, ['070318', '1a0b45', '3a1266', '0a0626'])); s, c = surf(); stars(c, 220, 1, 330)
    cx = [150, 262, 356, 462, 600]; rot = [-.12, .08, 0, -.05, .1]
    for t, x, r in zip('SHICK', cx, rot): path(c, t, x, 262 + 10 * math.sin(x / 60), 190, rot=r)
    pth = c.copy_path(); c.new_path(); sh, d = surf()
    d.append_path(pth); d.set_source_rgba(0, 0, 0, .8); d.set_line_width(30); d.stroke()
    c.append_path(pth); c.set_source_rgb(1, 1, 1); c.set_line_width(18); c.stroke(); c.append_path(pth); c.set_source_rgb(*hexc('2a0a5a')); c.set_line_width(12); c.stroke()
    c.append_path(pth); c.save(); c.clip(); c.set_source(lin(115, 270, 'fff27a', 'ff9a2e', 'ff2e88', '7a1dff')); c.paint()
    for k, col in enumerate(['ffffff', '35e0ff', '1a49d8']):
        c.set_source_rgba(*hexc(col), [.9, .95, 1][k]); c.move_to(0, 700)
        for x in range(0, 805, 5): c.line_to(x, 196 + k * 11 + 11 * math.sin(x / 17 + 1))
        c.line_to(800, 700); c.fill()
    c.set_source_rgba(1, 1, 1, .28); c.rectangle(0, 100, 800, 48); c.fill(); c.restore()
    path(c, 'MEGADEMO', 520, 308, 40); q = c.copy_path(); c.set_source_rgb(*hexc('2a0a5a')); c.set_line_width(9); c.stroke(); c.append_path(q); c.set_source(lin(275, 308, 'ffffff', '7ae8ff')); c.fill()
    for x, y, r in [(70, 120, 16), (715, 118, 20), (410, 92, 13), (690, 300, 14), (95, 305, 11), (300, 312, 9)]: star4(c, x, y, r)
    t = "Then maybe more action...  Yes, it seems better!"; e, k = surf(); path(k, t, 400, 430, 34, 'DejaVu Sans'); q = k.copy_path(); k.set_source_rgb(0, 0, 0); k.set_line_width(6); k.stroke(); k.append_path(q); k.set_source(lin(400, 436, 'fffbd0', 'ffd21a', 'ff8a00')); k.fill(); e = img(e)
    w = np.asarray(b).copy(); a = np.asarray(over(b, glow(img(sh), 10), glow(img(s), 14, .55), img(s), glow(e, 8, .7), e)).astype(float); y0 = 452
    out = a.copy(); hh = (H - y0) * S
    for i in range(hh):
        yy = y0 * S - 1 - int(i * 1.0) ; dx = int(5 * S * math.sin(i / S / 5.5) * (.25 + i / hh)); f = .62 * (1 - i / hh) + .1
        out[y0 * S + i] = np.roll(a[yy], dx, 0) * [f * .45, f * .95, f * 1.15, 1] + [4, 18, 46, 0]
    out[..., 3] = 255; out[y0 * S:y0 * S + 3, :, :3] = [150, 235, 255]; return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGBA')

def p2():
    r = random.Random(4); a = np.zeros((H, 3)); r2 = [('ff2e6a', 40), ('ffc21a', 34), ('1ad0ff', 44), ('7a3cff', 38), ('2ee86a', 30), ('ff7a1a', 36), ('ff4ad8', 32), ('3a6aff', 46)]
    for k in range(34):
        col, w = r2[k % 8]; y = (k * 53.7 + 30 * math.sin(k * 1.9)) % 640 - 20; h = w * (.45 + .4 * abs(math.sin(k * 2.3))); yy = (np.arange(H) - y) / h
        m = np.clip(1 - yy * yy, 0, 1)[:, None]; base = np.array(hexc(col)) * 255; v = base * m ** 1.1 + 170 * np.clip(m - .82, 0, 1) * 5 * .9; a = np.where(m > .02, v, a)
    A = np.repeat(np.repeat(a[:, None], W * S, 1), S, 0); b = arr(A)
    inv = np.repeat(np.repeat(np.roll(a, 190, 0)[:, None], W * S, 1), S, 0) * .9 + 20
    s, c = surf(); c.set_source_rgb(1, 1, 1); c.set_line_width(26); c.arc(400, 232, 158, 0, 7); c.stroke()
    bolt = [(452, 40), (330, 220), (398, 226), (292, 330), (352, 330), (268, 470), (470, 282), (404, 276), (520, 172), (438, 166)]
    c.move_to(*bolt[0]); [c.line_to(*p) for p in bolt[1:]]; c.close_path(); c.fill(); m = img(s); mk = m.split()[3]
    sh = Image.new('RGBA', m.size, (0, 0, 0, 0)); sh.putalpha(mk.filter(ImageFilter.MaxFilter(9))); f = arr(inv); f.putalpha(mk); ed = Image.new('RGBA', m.size, (255, 255, 255, 255)); ed.putalpha(Image.fromarray(np.clip(np.asarray(mk).astype(int) - np.asarray(mk.filter(ImageFilter.MinFilter(5))), 0, 255).astype(np.uint8)))
    s, c = surf(); c.rectangle(170, 500, 460, 62); c.set_source_rgba(0, 0, 0, .86); c.fill_preserve(); c.set_source(lin(500, 562, 'ffffff', '8a94b0', 'ffffff')); c.set_line_width(4); c.stroke()
    c.rectangle(176, 504, 448, 54); c.clip(); path(c, "I MADE IT!!  ...BUT WHAT'S THIS?", 400, 541, 27); c.set_source(lin(518, 542, 'ffffff', '9fe8ff')); c.fill()
    return over(b, glow(sh, 9, .9), sh, f, ed, img(s))

def p3():
    X, Y = grid(); b = arr(ramp(np.hypot((X - 400) / 520, (Y - 330) / 420), ['1b2c66', '0c1236', '03040f'])); s, c = surf(); stars(c, 160, 7)
    e, k = surf(); k.transform(cairo.Matrix(1, 0, -.42, 1, 72, 0)); polys = [[(190, 60), (350, 60), (350, 88), (240, 88), (240, 104), (330, 104), (330, 130), (240, 130), (240, 146), (350, 146), (350, 174), (190, 174)], [(385, 60), (545, 60), (545, 88), (433, 88), (433, 104), (545, 104), (545, 174), (385, 174), (385, 146), (497, 146), (497, 130), (385, 130)], [(580, 60), (630, 60), (630, 174), (580, 174)]]
    for q in polys: k.move_to(*q[0]); [k.line_to(*p) for p in q[1:]]; k.close_path()
    pp = k.copy_path(); k.set_source_rgb(*hexc('0a1430')); k.set_line_width(12); k.stroke(); k.append_path(pp); k.set_source(lin(60, 174, 'f4fbff', '7fb4e8', '1c3f86', 'e8f4ff', '5a8ac8')); k.fill(); k.append_path(pp); k.set_source_rgba(1, 1, 1, .9); k.set_line_width(2); k.stroke()
    F = {'S': '0111110000011100000100000111110'}; rows = {'S': ['01110', '10001', '10000', '01110', '00001', '10001', '01110'], 'H': ['10001', '10001', '10001', '11111', '10001', '10001', '10001'], 'I': ['111', '010', '010', '010', '010', '010', '111'], 'C': ['01110', '10001', '10000', '10000', '10000', '10001', '01110'], 'K': ['10001', '10010', '10100', '11000', '10100', '10010', '10001']}
    cols = ['ffffff', 'ffe21a', '3affd0', '4ab8ff', 'c45aff', 'ff4aa8', 'ff8a2a']; pts = []; x = 0
    for ch in 'SHICK':
        for j, rw in enumerate(rows[ch]):
            for i, v in enumerate(rw):
                if v == '1': pts.append((x + i, j))
        x += len(rows[ch][0]) + 1
    n = x - 1; L = []
    for i, j in pts:
        u = (i - n / 2) / n; an = u * 2.5; z = math.cos(an); px = 400 + 410 * math.sin(an) * .93; sc = .62 + .5 * z; L.append((z, px, 318 + (j - 3) * 25 * sc + 48 * math.sin(u * 5 + .6), 12.5 * sc, cols[j]))
    m, d = surf(); L.sort()
    for z, px, py, r, col in L: ball(d, px, py, r, col)
    m = img(m); rf = m.transpose(Image.FLIP_TOP_BOTTOM); q = np.zeros((H * S, W * S, 4), np.uint8); a = np.asarray(rf); o = 470 * S; q[o:] = a[:H * S - o]; q[..., 3] = (q[..., 3] * np.clip(.42 - (np.arange(H * S)[:, None] - 478 * S) / (280 * S), 0, .42)).astype(np.uint8); q[:478 * S] = 0
    return over(b, img(s), glow(img(e), 14, .6), img(e), Image.fromarray(q, 'RGBA'), glow(m, 9, .55), m)

def p4():
    X, Y = grid(); a = ramp(Y / 560, ['0b1440', '37307c', 'a8487e', 'ff9a5a', 'ffe0a0']); d = np.hypot(X - 400, Y - 430); a += (np.exp(-(d / 120) ** 2) * 90)[..., None] * [1, .85, .5]; b = arr(a); s, c = surf(); r = random.Random(12); stars(c, 60, 3, 200)
    for h, col, ph in [(448, '6a3a78', 0), (478, '3f2a62', 2), (505, '1f2148', 4)]:
        c.set_source_rgb(*hexc(col)); c.move_to(0, 600); [c.line_to(x, h - 22 * math.sin(x / 95 + ph) - 9 * math.sin(x / 31 + ph * 2)) for x in range(0, 805, 5)]; c.line_to(800, 600); c.fill()
    texts = ["HI!!! IT'S THE FIRST", 'GOTCHA! BOY OH BOY', 'IN THIS SCROLL AND', "IT'S THE FIFTH DYCP", 'PROBABLY YOU TRUST', 'YES!!! SEVEN SCROLLS']; t, k = surf()
    for i, tx in enumerate(texts):
        for j, ch in enumerate(tx):
            y = 96 + j * 24; x = 165 + i * 94 + 34 * math.sin(j * .33 + i * 1.7)
            if y < 530 and ch != ' ':
                path(k, ch, x, y, 23); q = k.copy_path(); k.set_source_rgba(.04, .03, .15, .85); k.set_line_width(5); k.stroke(); k.append_path(q); k.set_source_rgb(*[min(1, .55 + v * .5) for v in hexc(['ff7a9a', 'ffd25a', '7affc8', '7ac8ff', 'd89aff', 'ffb07a'][i])]); k.fill()
    path(k, 'ONE FLP AND THREE DYCP ARE HARDER', 400, 372, 25); q = k.copy_path(); k.set_source_rgba(0, 0, 0, .8); k.set_line_width(7); k.stroke(); k.append_path(q); k.set_source(lin(350, 374, 'ffffff', 'ffe27a')); k.fill()
    v, g = surf()
    def leaf(x, y, an, l, col):
        g.save(); g.translate(x, y); g.rotate(an); g.move_to(0, 0); g.curve_to(l * .3, -l * .42, l * .8, -l * .3, l, 0); g.curve_to(l * .8, l * .3, l * .3, l * .42, 0, 0); g.set_source_rgb(*hexc(col)); g.fill(); g.move_to(0, 0); g.line_to(l * .85, 0); g.set_source_rgba(.85, 1, .6, .55); g.set_line_width(1); g.stroke(); g.restore()
    def vine(f, n, ph, w):
        P = [f(i / n, ph) for i in range(n + 1)]
        for col, lw in [('0c2a12', w + 3), ('2f7a2a', w), ('8fd05a', w * .3)]: g.move_to(*P[0]); [g.line_to(*p) for p in P[1:]]; g.set_source_rgb(*hexc(col)); g.set_line_width(lw); g.stroke()
        for i in range(2, n, 3):
            x, y = P[i]; an = math.atan2(P[i][1] - P[i - 1][1], P[i][0] - P[i - 1][0]) + r.choice([-1, 1]) * r.uniform(.6, 1.3); leaf(x, y, an, r.uniform(17, 29), r.choice(['1f6a28', '2f9a34', '5cc048', '3fae5a']))
    for side in (30, 770):
        for ph in (0, 2.1, 4.2): vine(lambda u, p, sd=side: (sd + 20 * math.sin(u * 15 + p) + 6 * math.sin(u * 41 + p), 610 - 610 * u), 74, ph, 6)
    for ph in (0, 2.1, 4.2): vine(lambda u, p: (800 * u, 24 + 14 * math.sin(u * 20 + p) + 4 * math.sin(u * 53 + p)), 96, ph, 6)
    for x, y, col in [(38, 150, 'ff4a7a'), (760, 105, 'ffd23a'), (775, 300, 'ff5ad8'), (28, 390, 'ffe05a'), (752, 430, 'ff3a4a'), (190, 26, 'ff4a4a'), (640, 28, 'e05aff'), (90, 34, 'ffc83a')]:
        for z in range(6): g.set_source_rgb(*hexc(col)); g.arc(x + 9 * math.cos(z * 1.047), y + 9 * math.sin(z * 1.047), 7, 0, 7); g.fill()
        ball(g, x, y, 5, 'fff0a0')
    path(g, 'ESI', 400, 66, 66, sx=1.5); q = g.copy_path(); g.set_source_rgb(*hexc('0c2a12')); g.set_line_width(14); g.stroke(); g.append_path(q); g.set_source(lin(18, 66, 'fbffd0', 'a8e84a', '2f8a2a')); g.fill()
    for i in range(420):
        x = r.uniform(-5, 805); h = r.uniform(26, 78); l = r.uniform(-16, 16); z = i / 420; g.move_to(x - 4, 602); g.curve_to(x - 3, 600 - h * .5, x + l * .4, 600 - h * .8, x + l, 600 - h); g.curve_to(x + l * .5 + 3, 600 - h * .7, x + 5, 600 - h * .4, x + 5, 602); g.set_source_rgb(.06 + .16 * z + .08 * r.random(), .22 + .4 * z + .12 * r.random(), .1 + .1 * z); g.fill()
    v = img(v); return over(b, img(s), glow(img(t), 5, .5), img(t), glow(v, 5, .5), v)

def p5():
    X, Y = grid(); b = arr(ramp(Y / H, ['12061f', '2a0c3f', '120824'])); a = np.asarray(b).astype(float); bw = ((X // 50 + (Y // 25).astype(int) % 2 * .5) % 1); br = ((Y % 25 < 1.6) | (((X + (Y // 25 % 2) * 25) % 50) < 1.6)); a[br] *= [.45, .45, .5, 1]; d = np.hypot(X - 400, (Y - 400) * 1.5); a[..., :3] += (np.exp(-(d / 260) ** 2) * 60)[..., None] * [1, .35, 1.1]; b = arr(a[..., :3])
    s, c = surf(); L = {'S': ('ff3ad0', [[(212, 290), (120, 372), (222, 432), (118, 520)]]), 'H': ('3aff7a', [[(278, 300), (254, 486)], [(268, 394), (330, 412)], [(326, 310), (342, 524)]]), 'A': ('ffe82a', [[(420, 312), (372, 470), (472, 490), (424, 312)]]), 'C': ('3ad8ff', [[(566, 330), (512, 312), (490, 410), (548, 474)]]), 'K': ('ff3ad0', [[(604, 304), (622, 500)], [(668, 336), (616, 410), (690, 444)]])}
    for w, f in [(30, 0), (22, 1), (8, 2)]:
        for col, st in L.values():
            for q in st:
                c.move_to(*q[0]); [c.line_to(*p) for p in q[1:]]; h = hexc(col); c.set_source_rgb(*([v * .28 for v in h] if f == 0 else h if f == 1 else [min(1, v * .3 + .75) for v in h])); c.set_line_width(w); c.stroke()
    path(c, 'TM', 730, 322, 18); c.set_source_rgb(1, 1, 1); c.fill()
    n = img(s); t, k = surf(); 
    for i, ch in enumerate('GREETINGS'):
        x = 72 + i * 82; y = 160 + 62 * math.sin(i * .85 + .5); 
        for z in range(11, 0, -1): path(k, ch, x + z * .8, y + z, 96); k.set_source_rgb(.38 - z * .012, .12, .02); k.fill()
        path(k, ch, x, y, 96); q = k.copy_path(); k.set_source(lin(y - 72, y, 'fffbd8', 'ffd23a', 'ff7a1a', 'ffe27a')); k.fill(); k.append_path(q); k.set_source_rgba(1, 1, 1, .9); k.set_line_width(1.6); k.stroke()
    t = img(t); a = glow(n, 26, 1.0); return over(b, a, glow(n, 10, .9), n, glow(Image.eval(t, lambda v: v), 8, .4), t)

def p6():
    X, Y = grid(); hy = 300; d = np.abs(Y - hy) - 62; z = 9000 / np.maximum(d + 5, .6); u = (X - 400) * z / 200 + 266; w = z + 40; e = z / 260
    ch = ((np.floor(u / 26 * 1.0) + np.floor(w / 34)) % 2); fu = np.minimum(u / 26 % 1, 1 - u / 26 % 1); vein = .5 + .5 * np.sin(u * .16 + 3 * np.sin(w * .1 + u * .06)); lt = ramp(vein, ['cfd8f0', 'ffffff', 'e6ecff']); dk = ramp(vein, ['1b1140', '3a1f7a', '24145a']); a = np.where(ch[..., None] > 0, lt, dk)
    fog = np.clip(1.15 * np.exp(-d / 20), 0, 1)[..., None]; hz = np.where((Y > hy)[..., None], [255, 120, 190], [90, 190, 255]); a = a * (1 - fog) + hz * fog; m = d < 0; g = ramp((Y - hy + 62) / 124, ['5abeff', '2a2f8a', '160a3a', '6a1f7a', 'ff78be']); a = np.where(m[..., None], g, a); a *= (1 - .35 * np.clip(np.hypot((X - 400) / 560, (Y - 300) / 420) - .5, 0, 1))[..., None]; b = arr(a)
    s, c = surf(); stars(c, 0, 1); path(c, 'YEEEEAAAHHH !!!   I DID IT AT LAST !!!', 400, 312 + 0, 33); q = c.copy_path(); c.set_source_rgba(.04, .01, .15, .9); c.set_line_width(8); c.stroke(); c.append_path(q); c.set_source(lin(286, 314, 'ffffff', 'fff07a', 'ffa03a')); c.fill(); t = img(s); return over(b, glow(t, 9, .7), t)

def p7():
    X, Y = grid(); b = arr(ramp(np.hypot((X - 400) / 620, (Y - 230) / 460), ['2460d8', '10308a', '050f3a'])); s, c = surf(); N = 780
    sh, d = surf(); P = []
    for i in range(N):
        t = i * .1008; k = i / N; P.append((400 + 285 * math.sin(t + k * 1.0), 218 + 148 * math.cos(t - k * 1.25), i))
    for x, y, i in P: d.arc(x + 9, y + 15, 17, 0, 7); d.set_source_rgba(0, 0, .1, 1); d.fill()
    for x, y, i in P: h = i / N; q = [int(127 + 127 * math.sin(6.283 * (h * 1.6 + o))) for o in (.08, .42, .75)]; ball(c, x, y, 17, '%02x%02x%02x' % (min(255, q[0] + 60), min(255, q[1] + 40), min(255, q[2] + 40)))
    path(c, '0780', 650, 452, 58, 'DejaVu Sans Mono'); q = c.copy_path(); c.set_source_rgba(0, 0, .1, .8); c.set_line_width(8); c.stroke(); c.append_path(q); c.set_source(lin(408, 452, 'ffffff', 'ffe03a')); c.fill()
    for i, l in enumerate(['THIS PART HAS BEEN CODED BY MAT,', 'GRAPHICS AND MUSIC BY ZIUTEK.', 'AND THIS IS THE CONTINUATION OF', 'MY ADVENTURE WITH BALLS ...█']):
        for o, col in [(2, (0, 0, .12)), (0, (1, .95, .6))]: c.select_font_face('DejaVu Sans Mono', 0, 1); c.set_font_size(25); c.move_to(60 + o, 480 + i * 32 + o); c.set_source_rgb(*col); c.show_text(l)
    return over(b, glow(img(sh), 7, .4), img(s))

def p8():
    X, Y = grid(); a = np.zeros((H * S, W * S, 3)) + [5, 4, 20]
    for x, y, r, col, k in [(180, 160, 260, (110, 30, 150), 1), (620, 420, 300, (10, 80, 150), 1), (520, 120, 200, (170, 40, 90), .7), (260, 480, 210, (20, 110, 120), .7)]: n = 1 + .35 * np.sin(X / 47 + 2 * np.sin(Y / 61)) * np.sin(Y / 39 + X / 90); a += (np.exp(-(((X - x) ** 2 + (Y - y) ** 2) / r ** 2)) * k * n)[..., None] * col
    b = arr(a); s, c = surf(); stars(c, 500, 1, H, .8); stars(c, 160, 2, H, 1.4); [star4(c, x, y, r, .95) for x, y, r in [(90, 90, 13), (700, 70, 17), (740, 330, 10), (60, 400, 11), (420, 60, 9)]]
    t, k = surf()
    for i, (ch, f, dy) in enumerate(zip('SHICK', [.96, .55, .9, -.35, .8], [-20, 25, 48, 8, -30])):
        x = 136 + i * 132; y = 235 + dy; an = math.acos(max(-1, min(1, f))); h = 58; dp = 20
        for z in range(14, -1, -1):
            zz = z / 14 * dp; k.save(); k.translate(x, y - zz * math.sin(an)); k.scale(1, f); k.rectangle(-56, -h, 112, 2 * h); k.new_path() ; k.select_font_face(FONT, 0, 1); k.set_font_size(158); e = k.text_extents(ch); k.move_to(-e.x_bearing - e.width / 2, -e.y_bearing - e.height / 2); k.text_path(ch)
            if z: v = .25 + .3 * (1 - z / 14); k.set_source_rgb(v * .5, v * .35, v); k.fill(); k.restore()
            else: g = lin(-60, 60, 'ffffff', '8fe0ff', '3a6aff', 'c04aff'); q = k.copy_path(); k.set_source(g); k.fill(); k.append_path(q); k.restore(); k.set_source_rgba(1, 1, 1, .95); k.set_line_width(2); k.stroke()
    t = img(t); m, d = surf(); tx = 'YOU PROBABLY KNOW THAT THIS IS THE END'; x = 34
    for ch in tx:
        y = 505 + 38 * math.sin(x / 125); d.select_font_face(FONT, 0, 1); d.set_font_size(32); adv = d.text_extents(ch).x_advance; path(d, ch, x, y, 32, rot=.3 * math.cos(x / 125), mid=False); d.set_source(lin(y - 26, y, 'ffffff', 'ffb0e8')); d.fill(); x += adv * .97 + .4
    m = img(m); return over(b, img(s), glow(t, 18, .7), t, glow(m, 7, .8), m)

if __name__ == '__main__':
    out, sheet = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True); F = []
    for i, f in enumerate([p1, p2, p3, p4, p5, p6, p7, p8], 1): im = f().convert('RGB').resize((W, H), Image.LANCZOS); im.save('%s/shick%d.png' % (out, i)); F.append(im)
    s = Image.new('RGB', (2 * W + 30, 4 * H + 50), (24, 24, 28))
    for i, im in enumerate(F): s.paste(im, (10 + i % 2 * (W + 10), 10 + i // 2 * (H + 10)))
    s.save(sheet)
