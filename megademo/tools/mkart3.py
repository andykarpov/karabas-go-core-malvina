#!/usr/bin/env python3
"""Part 3's pictures -> art/part3.c.   mkart3.py text.txt out.c
The logo (wider at the top, as there) four times, each a quarter of a pixel further right, of levels: 0 nothing, 1-15 the glow,
16-31 the glow to the dark outline, 32-47 the outline to the white edge, 48-63 the edge to the metal. A ball of 18 sizes: alpha
and "material", how dark or how white its own colour is there. The letters are 5 x 7 dots, a byte a column, the top is bit 0."""
import sys, cairo, numpy as np
from PIL import Image, ImageFilter
S = 4
def cover(draw, w, h):
    s = cairo.ImageSurface(cairo.FORMAT_A8, w * S, h * S); c = cairo.Context(s); c.scale(S, S); draw(c); s.flush()
    return (np.ndarray((h * S, s.get_stride()), np.uint8, bytes(s.get_data()))[:, :w * S].astype(float) / 255).reshape(h, S, w, S).mean((1, 3))
LW, LH, TOP, TALL = 496, 144, 15, 114
P = [[(190, 60), (350, 60), (350, 88), (240, 88), (240, 104), (330, 104), (330, 130), (240, 130), (240, 146), (350, 146), (350, 174), (190, 174)],
     [(385, 60), (545, 60), (545, 88), (433, 88), (433, 104), (545, 104), (545, 174), (385, 174), (385, 146), (497, 146), (497, 130), (385, 130)], [(580, 60), (630, 60), (630, 174), (580, 174)]]
def shape(k):
    def f(c, w=0):
        c.set_line_join(cairo.LINE_JOIN_MITER)
        for q in P:
            for i, (x, y) in enumerate(q):
                y -= 60; px = LW / 2 + k / 4 + (x - 410) * (1.03 - .28 * y / TALL); (c.line_to if i else c.move_to)(px, y + TOP)
            c.close_path()
        if w: c.set_line_width(w); c.stroke_preserve()
        c.fill()
    return f
def edge(k):                                             # inside the letters, 2 pixels wide
    def f(c):
        shape(k)(c); return
    full = cover(f, LW, LH); st = cover(lambda c: (path_only(c, k), c.set_line_width(3.2), c.stroke()), LW, LH); return np.minimum(full, st)
def path_only(c, k):
    for q in P:
        for i, (x, y) in enumerate(q):
            y -= 60; px = LW / 2 + k / 4 + (x - 410) * (1.03 - .28 * y / TALL); (c.line_to if i else c.move_to)(px, y + TOP)
        c.close_path()
def rle(row):
    o = []; i = 0
    while i < len(row):
        j = i
        while j < len(row) and row[j] == row[i] and j - i < 255: j += 1
        o += [j - i, int(row[i])]; i = j
    return o
data, rows, L0 = [], [], None
for k in range(4):
    out = cover(lambda c: shape(k)(c, 11), LW, LH); fill = cover(shape(k), LW, LH); ed = edge(k)
    gl = np.asarray(Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(6))) / 255 * .62
    L = np.round(gl * 15); L = np.where(out > .04, 16 + np.round(out * 15), L); L = np.where(fill > .04, 32 + np.round(fill * 15), L)
    inner = np.clip(fill - ed, 0, 1); L = np.where(inner > .04, 48 + np.round(inner * 15), L).astype(np.uint8); at = []
    if L0 is None: L0 = L
    for r in L: at.append(len(data)); data += rle(r)
    rows.append(at)
# ---------------------------------------------------------------- the balls
BOX, SIZES, MATS = 28, 18, 32; NDARK = 20
mats = [(round(255 * (.16 + .84 * i / (NDARK - 1))), 0) for i in range(NDARK)] + [(255, round(255 * (i + 1) / (MATS - NDARK))) for i in range(MATS - NDARK)]
balls = []
for k in range(SIZES):
    d = 9 + k; r = d / 2; n = d + 2; c = n / 2; Q = 8; v = (np.arange(n * Q) + .5) / Q - c; X, Y = np.meshgrid(v, v); q = (X * X + Y * Y) / (r * r); inside = q < 1
    Z = np.sqrt(np.clip(1 - q, 0, 1)); l = np.array([-.42, -.55, .72]); l /= np.linalg.norm(l); nl = np.clip((X * l[0] + Y * l[1]) / r + Z * l[2], 0, 1)
    rim = np.clip(((X * .5 + Y * .62) / r - .42) * 1.1, 0, 1) * .22; sh = np.clip(.2 + .86 * nl + rim, 0, 1); sp = np.clip((nl - .86) / .13, 0, 1) ** 1.6
    f = lambda a: a.reshape(n, Q, n, Q).mean((1, 3)); al = f(inside * 1.); w = np.where(al > 0, al, 1); sh = f(sh * inside) / w; sp = f(sp * inside) / w
    m = np.where(sp > .04, NDARK - 1 + np.round(sp * (MATS - NDARK)), np.clip(np.round((sh - .16) / .84 * (NDARK - 1)), 0, NDARK - 1)).astype(int); A = np.round(al * 15).astype(int)
    b = np.zeros((BOX, BOX, 2), int); b[:n, :n, 0] = A; b[:n, :n, 1] = m * (A > 0); balls += b.reshape(-1).tolist()
# ---------------------------------------------------------------- the letters
FONT = '''! 00005F0000|" 0007000700|& 3649552250|' 0005030000|( 001C224100|) 0041221C00|+ 08083E0808|, 0050300000|- 0808080808|. 0060600000|0 3E5149453E|2 4261514946|3 2141454B31
: 0036360000|? 0201510906|A 7E1111117E|B 7F49494936|C 3E41414122|D 7F4141221C|E 7F49494941|F 7F09090901|G 3E4149497A|H 7F0808087F|I 00417F4100|J 2040413F01|K 7F08142241|L 7F40404040|M 7F020C027F|N 7F0408107F
O 3E4141413E|P 7F09090906|Q 3E4151215E|R 7F09192946|S 4649494931|T 01017F0101|U 3F4040403F|V 1F2040201F|W 3F4038403F|X 6314081463|Y 0708700807|Z 6151494543'''
font = {e[0]: bytes.fromhex(e[2:]) for e in FONT.replace('\n', '|').split('|')}
# ---------------------------------------------------------------- the reflections: the ball upside down, flatter, pale
FLAT = 18; pale = []
for k in range(SIZES):
    n = 11 + k; h = max(5, round(n * .6)); src = np.array(balls[k * BOX * BOX * 2:(k + 1) * BOX * BOX * 2]).reshape(BOX, BOX, 2)[:n, :n][::-1]
    b = np.zeros((FLAT, BOX, 2), int)
    for y in range(h): r = src[min(n - 1, int((y + .5) * n / h))]; b[y, :n, 0] = np.round(r[:, 0] * .36); b[y, :n, 1] = r[:, 1]
    pale += b.reshape(-1).tolist()
# ---------------------------------------------------------------- the sky by strips of 12 lines: how much of its dark and of its light colour at the top and the foot of each
HOR, STRIP = 468, 12
def sky(y, floor):
    if floor: f = (y - HOR) / (600 - HOR); return .12, .5 * (1 - f) ** 1.5
    s = (y / HOR) ** 2.2; return .18 * (1 - s), .88 * s
skies = [[round(256 * v) for v in sky(i * STRIP, i * STRIP >= HOR) + sky((i + 1) * STRIP, i * STRIP >= HOR)] for i in range(600 // STRIP)]
# ---------------------------------------------------------------- the tune: the drums of each bar, the shape of the line in it
pat, order, o = {}, [], 0
for l in open(sys.argv[1].replace('text', 'music')):
    if l[0] == '#': continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/')[0] for x in l.split()]
    else: q, *v = l.split(); pat[q] = v
hits = [[sum(1 << i for i, x in enumerate(pat[a]) if x[-1] == m) for m in 'ks'] for a in order]
WAVE, RINGS, TWIST, HOP, GLOBE = range(5); form = []
for n, f in ((12, WAVE), (8, RINGS), (8, WAVE), (8, TWIST), (8, HOP), (8, GLOBE), (8, RINGS), (8, WAVE), (8, TWIST), (8, HOP), (8, WAVE), (8, GLOBE), (8, RINGS), (4, WAVE), (8, GLOBE)): form += [f] * n
assert len(form) == len(order)
text = next(l.rstrip('\n')[2:] for l in open(sys.argv[1]) if l[0] == 'Y'); chars = ' ' + ''.join(sorted(set(text) - {' '})); font[' '] = bytes(5)
out = ['/* made by tools/mkart3.py: do not edit */', '#include "part3.h"']
def body(v, k=40): return [','.join(map(str, v[i:i + k])) + ',' for i in range(0, len(v), k)]
out += ['const uint32_t p3_row[4][LH] = {'] + ['{' + ','.join(map(str, r)) + '},' for r in rows] + ['};', 'const uint8_t p3_logo[%d] = {' % len(data)] + body(data) + ['};']
out += ['__attribute__((aligned(2))) const uint8_t p3_ball[SIZES][BOX * BOX][2] = {'] + ['{' + ','.join('{%d,%d}' % (balls[i], balls[i + 1]) for i in range(k * BOX * BOX * 2, (k + 1) * BOX * BOX * 2, 2)) + '},' for k in range(SIZES)] + ['};']
out += ['__attribute__((aligned(2))) const uint8_t p3_pale[SIZES][FLAT * BOX][2] = {'] + ['{' + ','.join('{%d,%d}' % (pale[i], pale[i + 1]) for i in range(k * FLAT * BOX * 2, (k + 1) * FLAT * BOX * 2, 2)) + '},' for k in range(SIZES)] + ['};']
out += ['const uint16_t p3_sky[STRIPS][4] = { %s };' % ', '.join('{%d,%d,%d,%d}' % tuple(s) for s in skies), 'const uint16_t p3_hits[BARS3][2] = { %s };' % ', '.join('{%d,%d}' % tuple(h) for h in hits), 'const uint8_t p3_form[BARS3] = { %s };' % ','.join(map(str, form))]
out += ['const uint8_t p3_mat[MATS][2] = { %s };' % ', '.join('{%d,%d}' % m for m in mats)]
out += ['const uint8_t p3_font[%d][5] = {' % len(chars)] + ['{' + ','.join(map(str, font[c])) + '},' for c in chars] + ['};', 'const uint8_t p3_text[%d] = {' % len(text)] + body([chars.index(c) for c in text]) + ['};']
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
open(sys.argv[2].replace('part3.c', 'part3_at.h'), 'w').write('/* made by tools/mkart3.py */\n' + ''.join('#define %s %d\n' % q for q in (('LW', LW), ('LH', LH), ('LTOP', TOP), ('LTALL', TALL), ('BOX', BOX), ('SIZES', SIZES), ('MATS', MATS), ('FLAT', FLAT), ('HOR', HOR), ('STRIP', STRIP), ('STRIPS', len(skies)), ('BARS3', len(order)), ('CHARS', len(text)))))
print('logo %d bytes, %d letters, text %d' % (len(data), len(chars), len(text)))
