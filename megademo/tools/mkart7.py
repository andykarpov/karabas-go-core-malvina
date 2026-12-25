#!/usr/bin/env python3
"""Part 7 (docs/PLAN.md, О57.8): letters, digits, the badge, the light on a ball, the words.
mkart7.py text/part7.txt art/part7.c build/blue7.bin     (cairo, numpy, DejaVu Sans Mono)"""
import sys, math
import numpy as np, cairo
def mask(w, h, draw, stroke=0):                          # 0..1, w x h
    f = cairo.ImageSurface(cairo.FORMAT_A8, w, h); c = cairo.Context(f); draw(c)
    if stroke: c.set_line_width(stroke); c.set_line_join(cairo.LINE_JOIN_ROUND); c.stroke_preserve()
    c.fill(); return np.frombuffer(f.get_data(), np.uint8).reshape(h, f.get_stride())[:, :w] / 255.
def word(s, x, y, size, sx=1):
    def d(c): c.select_font_face('DejaVu Sans Mono', 0, 1); c.set_font_size(size); c.translate(x, y); c.scale(sx, 1); c.move_to(0, 0); c.text_path(s); c.identity_matrix()
    return d
def nib(face, under):                                    # 0..7 what is under the letter, 8..15 the way from it to the letter
    q = np.where(face > .05, 7 + np.round(face * 8), np.round(np.clip(under, 0, 1) * 7)).astype(np.uint8); return (q[:, 0::2] << 4 | q[:, 1::2]).reshape(-1)
text = [l.rstrip('\n').ljust(32) for l in open(sys.argv[1])]; assert len(text) % 4 == 0 and max(map(len, text)) == 32
used = sorted(set(''.join(text)) - {' '}); font = []
FW, FH, DW, DH, BW, BH, R, PIC = 18, 32, 40, 64, 64, 40, 17, 36
for ch in used: font.append(nib(mask(FW, FH, word(ch, 0, 24, 25)), mask(FW, FH, word(ch, 2, 26, 25))))
digits = [nib(mask(DW, DH, word(ch, 3, 52, 58)), mask(DW, DH, word(ch, 3, 52, 58), 8)) for ch in '0123456789']
def badge(c):                                            # E.S.I.: the S is a lightning, over the edge of the frame
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    for a, b, x, y in ((3, 8, 58, 24), (6, 11, 52, 18)): c.rectangle(a, b, x, y)
def letters(c):
    for x, y, w, h in ((11, 14, 3, 12), (14, 14, 6, 3), (14, 18.5, 5, 3), (14, 23, 6, 3), (47, 14, 9, 3), (50, 17, 3, 6), (47, 23, 9, 3)): c.rectangle(x, y, w, h)
def bolt(c):
    p = [(39, 1), (22, 21), (31, 21), (24, 39), (43, 17), (34, 17)]; c.move_to(*p[0]); [c.line_to(*q) for q in p[1:]]; c.close_path()
hole = mask(BW, BH, bolt, 5); f = np.maximum(np.maximum(mask(BW, BH, badge) * (1 - hole), mask(BW, BH, letters)), mask(BW, BH, bolt)); sh = np.zeros_like(f); sh[2:, 2:] = f[:-2, :-2]
bad = nib(f, np.maximum(sh, hole * .8))
# the ball at every half of a pixel: byte 1 how much of its colour (0..31) << 3 | how much white (0..7), byte 2 how solid (0..15)
ball = []
for hy in (0, .5):
    for hx in (0, .5):
        y, x = (np.mgrid[0:PIC * 8, 0:PIC * 8] + .5) / 8; x -= PIC / 2 + hx; y -= PIC / 2 + hy; r = np.hypot(x, y) / R; z = np.sqrt(np.clip(1 - r * r, 0, 1))
        d = np.clip(-.42 * x / R - .52 * y / R + .74 * z, 0, 1); h = np.clip(-.36 * x / R - .46 * y / R + .81 * z, 0, 1)
        k = (.20 + .86 * d) * (1 - .55 * np.clip((r - .86) / .14, 0, 1)) + .16 * np.clip(.5 * x / R + .6 * y / R, 0, 1) * np.clip((r - .55) / .3, 0, 1) * (r < .9); w = .92 * h ** 26 + .10 * h ** 5
        inn = (r <= 1).astype(float); box = lambda a: a.reshape(PIC, 8, PIC, 8).mean((1, 3)); cov = box(inn); den = np.maximum(cov, 1e-6)
        K = np.clip(np.round(box(k * inn) / den * 29), 1, 31).astype(int); W = np.clip(np.round(box(w * inn) / den * 7), 0, 7).astype(int); A = np.round(cov * 15).astype(int)
        ball.append(np.stack([np.where(A > 0, K << 3 | W, 0), A], 2).astype(np.uint8).reshape(-1))
n = np.arange(40) + .5 - 20; s = np.hypot(*np.meshgrid(n, n)); shade = np.clip(np.round(6.4 * (1 - np.clip((s - 9) / 11, 0, 1)) ** 1.3), 0, 6).astype(np.uint8)
# the blue: 16 depths from the middle to the corners x 16 phases of a slow wave of light; its palette lives in part7.c
y, x = np.mgrid[0:600, 0:800].astype(float); tau = 2 * math.pi
far = np.minimum(np.hypot((x - 400) / 565, (y - 230) / 420), 1) ** 1.6 * 15
phase = 2.9 * np.sin(tau * (x * 1.5 + 200) / 1024) + .8 * np.sin(tau * x * 3.25 / 1024) + 2.4 * np.sin(tau * y * 2 / 1024) + .7 * np.sin(tau * (y * 5 + 300) / 1024) + 2.7 * np.sin(tau * (x + y) / 1024) + (x + y) / 80
b2 = np.array([[0, 2], [3, 1]]); b4 = np.block([[4 * b2 + v for v in r] for r in b2]); b8 = np.block([[4 * b4 + v for v in r] for r in b2]); th = (np.tile(b8, (75, 100)) + .5) / 64
blue = (np.floor(far + th).clip(0, 15).astype(int) << 4 | np.floor(phase + np.roll(th[:, ::-1], 3, 0)).astype(int) & 15).astype(np.uint8); open(sys.argv[3], 'wb').write(blue.tobytes())
code = {c: i + 1 for i, c in enumerate(used)}; code[' '] = 0
def arr(name, a): return 'const uint8_t %s[%d] = {\n%s};\n' % (name, len(a), ''.join(','.join(map(str, a[i:i + 60])) + ',\n' for i in range(0, len(a), 60)))
with open(sys.argv[2], 'w') as o:
    o.write('/* made by tools/mkart7.py: do not edit */\n#include "part7.h"\n' + arr('p7_font', np.concatenate(font)) + arr('p7_digits', np.concatenate(digits)) + arr('p7_badge', bad) + arr('p7_ball', np.concatenate(ball)) + arr('p7_shade', shade.reshape(-1)) + arr('p7_text', [code[c] for l in text for c in l]))
with open(sys.argv[2].replace('.c', '_at.h'), 'w') as o:
    o.write('/* made by tools/mkart7.py: do not edit */\n' + ''.join('#define %s %d\n' % q for q in (('CHARS7', len(used)), ('FW7', FW), ('FH7', FH), ('DW7', DW), ('DH7', DH), ('BW7', BW), ('BH7', BH), ('PIC7', PIC), ('SHADE7', 40), ('BLUE7_LEN', 800 * 600), ('PAGES7', len(text) // 4))))
print('%d letters, %d pages of words' % (len(used), len(text) // 4))
