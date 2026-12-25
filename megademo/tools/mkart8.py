#!/usr/bin/env python3
"""Part 8 (docs/PLAN.md, О57.9): the five letters turned about their middle, the words' letters along a wave, the nebula.
mkart8.py text/part8.txt art/part8.c build/turn8.bin build/glyph8.bin build/sky8.bin [look.png]     (cairo, numpy, PIL, Lato)"""
import sys, math, struct
import numpy as np, cairo
from PIL import Image, ImageFilter
FONT = 'Lato Black'; S = 4
ANG, LW, LH, CY = 64, 136, 156, 88                       # the letters: 64 turns from upright to upside down, their middle at the line CY
CW, CH, BASE, TILT, HALF = 36, 36, 27, 9, 2              # the words: 9 slopes, 2 halves of a pixel down
def surf(w, h): f = cairo.ImageSurface(cairo.FORMAT_A8, w, h); return f, cairo.Context(f)
def arr(f, w, h): return np.frombuffer(f.get_data(), np.uint8).reshape(h, f.get_stride())[:, :w] / 255.
def box(a, s=S): h, w = a.shape; return a.reshape(h // s, s, w // s, s).mean((1, 3))
def blur(a, r): return np.asarray(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))) / 255.
# ---- the letters. Codes: 0 clear, 1-3 a glow, 4 half a side, 5 half the white line, 6-8 the side dark to light, 9 side and white, 10 white,
#      11 white and face, 12 face, 13 much white and side, 14 much face, 15 much white and face
def turned(ch, j):
    an = math.pi * j / (ANG - 1); f = math.cos(an); f = math.copysign(max(abs(f), .012), f); dp = 26 * math.sin(an); w, h = LW * S, LH * S
    def draw(c, z):
        c.scale(S, S); c.translate(LW / 2, CY - z * dp + dp * .25); c.scale(1, f); c.select_font_face(FONT, 0, 1); c.set_font_size(154); e = c.text_extents(ch)
        c.move_to(-e.x_bearing - e.width / 2, -e.y_bearing - e.height / 2); c.text_path(ch); c.identity_matrix(); c.scale(S, S)
    side = np.zeros((h, w)); tone = np.zeros((h, w)); N = max(1, int(abs(dp) * S / 2))
    for n in range(N, 0, -1):
        s, c = surf(w, h); draw(c, n / N); c.fill(); a = arr(s, w, h) > .5; side[a] = 1; tone[a] = 1 - n / N
    s, c = surf(w, h); draw(c, 0); c.fill_preserve(); face = arr(s, w, h).copy(); s2, c2 = surf(w, h); draw(c2, 0); c2.set_line_width(2.2); c2.set_line_join(cairo.LINE_JOIN_ROUND); c2.stroke(); line = arr(s2, w, h).copy()
    U = np.maximum(np.maximum(side, face), line); u = box(U); wh = box(line); fa = box(face * (1 - line)); sd = np.clip(u - wh - fa, 0, 1); tn = box(tone * side * (1 - np.maximum(face, line))) / np.maximum(sd, 1e-3)
    gl = blur(u, 7); out = np.zeros((LH, LW), np.uint8); g = np.clip(np.round(gl * 5.2), 0, 3).astype(int)
    k = [(6, 0, 0, 1), (9, .5, 0, .5), (10, 1, 0, 0), (11, .5, .5, 0), (12, 0, 1, 0), (13, .75, 0, .25), (14, .25, .75, 0), (15, .75, .25, 0)]
    t = np.maximum(u, 1e-3); v = np.stack([wh / t, fa / t, sd / t], 2); best = np.argmin(np.stack([((v - np.array(q[1:])) ** 2).sum(2) for q in k], 2), 2); code = np.array([q[0] for q in k])[best]
    code = np.where(code == 6, 6 + np.clip((tn * 3).astype(int), 0, 2), code); out = np.where(u >= .72, code, np.where(u >= .28, np.where(wh > sd, 5, 4), g)); out[:, [0, -1]] = 0
    return out.astype(np.uint8)
def pack(a):                                             # code << 4 | how many (0: the next byte says), 0 0 the line's end
    o = bytearray()
    for r in a:
        x = 0; n = len(r); last = n - int(np.argmax(r[::-1] > 0)) if r.any() else 0
        while x < last:
            e = x
            while e < last and r[e] == r[x]: e += 1
            m = e - x; o += bytes([int(r[x]) << 4 | m]) if m < 16 else bytes([int(r[x]) << 4, m]); x = e
        o += b'\0\0'
    return bytes(o)
look = {}; head = []; body = b''
for i, ch in enumerate('SHICK'):
    for j in range(ANG):
        a = turned(ch, j); rows = np.where(a.any(1))[0]; y0, y1 = int(rows[0]), int(rows[-1]) + 1; head += [struct.pack('>IBBH', len(body), y0, y1 - y0, 0)]; body += pack(a[y0:y1]); body += bytes(len(body) & 1); look[ch, j] = a
cut = [min(int(np.where(look[ch, j].any(0))[0][k] if k == 0 else LW - 1 - np.where(look[ch, j].any(0))[0][k]) for j in range(ANG) for k in (0, -1)) & ~3 for ch in 'SHICK']
turn = b''.join(head) + body; open(sys.argv[3], 'wb').write(turn)
# ---- the words
text = open(sys.argv[1]).read().rstrip('\n'); used = sorted(set(text) - {' '}); f, c = surf(8, 8); c.select_font_face(FONT, 0, 1); c.set_font_size(31); adv = [round(c.text_extents(ch).x_advance * .97 + .6) for ch in used]
cells = []
for i, ch in enumerate(used):
    for a in range(TILT):
        for hy in range(HALF):
            r = .304 * (a - TILT // 2) / (TILT // 2); m = []
            for ox, oy, st in ((0, 0, 0), (1.6, 2, 1.6)):
                s, c = surf(CW * S, CH * S); c.scale(S, S); c.select_font_face(FONT, 0, 1); c.set_font_size(31); e = c.text_extents(ch); c.translate(CW / 2 + ox, BASE + hy / 2 + oy); c.rotate(r); c.move_to(-e.x_advance / 2, 0); c.text_path(ch); c.fill_preserve()
                if st: c.set_line_width(st); c.stroke()
                m.append(box(arr(s, CW * S, CH * S)))
            q = np.where(m[0] > .05, 7 + np.round(m[0] * 8), np.round(m[1] * 7)).astype(np.uint8); cells.append((q[:, 0::2] << 4 | q[:, 1::2]).tobytes())
boxes = []                                                # of both phases: x, y, width, height
for c in range(0, len(cells), HALF):
    q = np.frombuffer(b''.join(cells[c:c + HALF]), np.uint8).reshape(HALF, CH, CW // 2); q = np.stack([q >> 4, q & 15], 3).reshape(HALF, CH, CW).any(0)
    x = np.where(q.any(0))[0]; y = np.where(q.any(1))[0]; boxes.append((int(x[0]), int(y[0]), int(x[-1] - x[0]) + 1, int(y[-1] - y[0]) + 1))
used_rows = np.where(np.array([np.frombuffer(q, np.uint8).reshape(CH, -1).any(1) for q in cells]).any(0))[0]; print('the words use the rows', used_rows[0], used_rows[-1], 'of', CH)
open(sys.argv[4], 'wb').write(b''.join(cells))
# ---- the nebula: 15 hues (teal, blue, violet, rose) x 16 depths of light; the palette is part8.c's
NW, NH = 896, 672; x, y = np.meshgrid(np.arange(NW) + .5, np.arange(NH) + .5); rnd = np.random.default_rng(8)
def cloud(n, sd):                                        # smooth noise, some octaves
    o = np.zeros((NH, NW)); amp = 1
    for k in range(5): g = rnd.normal(size=(n * NH // NW + 3, n + 3)).astype(np.float32); o += amp * np.asarray(Image.fromarray(g).resize((NW, NH), Image.BICUBIC)); amp *= .55; n *= 2
    return o * sd
wx, wy = cloud(3, 30), cloud(3, 30); X, Y = x + wx, y + wy; w = []
for cx, cy, r, k in ((300, 540, 230, .75), (690, 470, 310, 1.), (230, 200, 280, 1.), (590, 150, 220, .85)): w.append(np.exp(-(((X - cx) ** 2 + (Y - cy) ** 2) / r ** 2)) * k)
w = np.array(w); tot = w.sum(0); hue = (w * np.array([0, 1, 2, 3])[:, None, None]).sum(0) / np.maximum(tot, 1e-4) * 14 / 3; fil = 1 + .28 * np.tanh(cloud(6, 1.)) - .24 * np.exp(-(cloud(4, 1.) / .75) ** 2)
lum = np.clip(tot * fil, 0, 1.25) / 1.25 * 15; b2 = np.array([[0, 2], [3, 1]]); b4 = np.block([[4 * b2 + v for v in r] for r in b2]); b8 = np.block([[4 * b4 + v for v in r] for r in b2]); th = (np.tile(b8, (84, 112)) + .5) / 64
sky = (np.floor(hue + np.roll(th[:, ::-1], 3, 0)).clip(0, 14).astype(int) << 4 | np.floor(lum + th).clip(0, 15).astype(int)).astype(np.uint8); open(sys.argv[5], 'wb').write(sky.tobytes())
code = {c: i + 1 for i, c in enumerate(used)}; code[' '] = 0
def out(name, a): return 'const uint8_t %s[%d] = {\n%s};\n' % (name, len(a), ''.join(','.join(map(str, a[i:i + 60])) + ',\n' for i in range(0, len(a), 60)))
beam = []                                                # the star a letter comes out of: long thin rays, the brightest points first
for y in range(-62, 63):
    for x in range(-62, 63):
        p, q = max(abs(x), abs(y)), min(abs(x), abs(y)); a = min(15, 1800 // (112 + (x * x + y * y) * 5) + (62 - p) * 60 // (62 * (4 + q * q * 7)))
        if q <= 9 and a > 1 and (a > 3 or not (x ^ y) & 1): beam.append((-a, y * NW + x))
beam.sort()
with open(sys.argv[2], 'w') as o: o.write('/* made by tools/mkart8.py: do not edit */\n#include "part8.h"\n' + out('p8_text', [code[c] for c in text]) + out('p8_adv', [9] + adv) + 'const uint8_t p8_box[GLYPHS8 * TILT8][4] = {\n' + ''.join('{ %d, %d, %d, %d },%s' % (*q, '\n' if i % 9 == 8 else ' ') for i, q in enumerate(boxes)) + '};\n' + out('p8_beam', [-a for a, _ in beam]) + out('p8_beam_at', [q for _, q in beam]).replace('uint8_t', 'int32_t'))
with open(sys.argv[2].replace('.c', '_at.h'), 'w') as o:
    o.write('/* made by tools/mkart8.py: do not edit */\n' + ''.join('#define %s %s\n' % q for q in (('CUT8', '{ %d, %d, %d, %d, %d }' % tuple(cut)), ('FLARE8', len(beam)), ('ANG8', ANG), ('LW8', LW), ('LH8', LH), ('LCY8', CY), ('CW8', CW), ('CH8', CH), ('BASE8', BASE), ('TILT8', TILT), ('GLYPHS8', len(used)), ('LETTERS8', len(text)), ('TURN8_LEN', len(turn)), ('GLYPH8_LEN', len(b''.join(cells))), ('SKY8W', NW), ('SKY8H', NH))))
print('%d letters of %d kinds, turned %d, words %d, sky %d bytes' % (len(text), len(used), len(turn), len(b''.join(cells)), len(sky.tobytes())))
if len(sys.argv) > 6:
    im = np.zeros((5 * LH, 16 * LW), np.uint8)
    for i, ch in enumerate('SHICK'):
        for k in range(16): im[i * LH:(i + 1) * LH, k * LW:(k + 1) * LW] = look[ch, k * 63 // 15] * 17
    Image.fromarray(im).save(sys.argv[6])
