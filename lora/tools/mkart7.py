#!/usr/bin/env python3
"""Part 7: the logo in stripes that run (the palette), its light and bevel, the giant letters as holes, their reflection.   mkart7.py text out.h dir"""
import sys
from kit import *
txt, hdr, out = sys.argv[1:4]; L = [l for l in open(txt).read().split('\n') if l.strip()]; o = ''; X, Y = grid(); LH, LT = 446, 154      # the logo's lines, the line's lines
cols = ['2a3aff', 'ff2a3a', 'ff3ae0', '2ae04a', '2ae8f0', 'fff02a', 'ffffff', 'fff02a', '2ae8f0', '2ae04a', 'ff3ae0', 'ff2a3a', '2a3aff']; N = 96; p = (np.arange(N) + .5) / N
band = np.clip(ramp(p, cols) * (.82 + .25 * np.sin(p * 12 * 2 * math.pi))[:, None] + 12, 0, 255); save(out, 'band7', pal32(band)); o += '#define BAND7 %d\n' % N
B = bayer(H, W); ph = lambda t: np.floor((t % 1) * N + B).astype(int) % N
# the strokes of the sketch
tl = {'T': ['-.25,0 2.25,0', '1,0 1,2.25'], 'H': ['0,-.25 0,2.25', '2,-.25 2,2.25', '0,1 2,1'], 'E': ['2.25,0 0,0 0,2 2.25,2', '0,1 1.6,1'], 'L': ['0,-.25 0,2 2.25,2'], 'Y': ['0,-.25 0,1 2,1 2,-.25', '1,1 1,2.25'], 'R': ['0,2.25 0,0 2,0 2,1 0,1', '2,1.7 2,2.25'], 'A': ['0,2.25 0,0 2,0 2,2.25', '0,1 2,1'], 'I': ['0,-.25 0,2.25']}
OPEN = {'S': ['2.25,0 0,0 0,1 2,1 2,2 -.25,2'], '5': ['2.25,0 0,0 0,1 2,1 2,2 -.25,2'], 'C': ['2.25,0 0,0 0,2 2.25,2'], 'G': ['2.25,0 0,0 0,2 2,2 2,1 1.1,1'], '2': ['-.25,0 2,0 2,1 0,1 0,2 2.25,2'], '3': ['-.25,0 2,0 2,2 -.25,2', '.6,1 2,1'], 'F': ['2.25,0 0,0 0,2.25', '0,1 1.6,1'], 'P': ['0,2.25 0,0 2,0 2,1 0,1'], '7': ['-.25,0 2,0 2,2.25']}
def logo(lw):
    m, k = surf(); k.set_line_join(cairo.LINE_JOIN_MITER); k.set_line_cap(cairo.LINE_CAP_BUTT)
    for t, x, y, gap in (('THE', 122, 54, 88), ('LYRA', 58, 252, 50), ('II', 704, 252, 72)):
        for ch in t:
            for q in tl[ch]:
                for i, z in enumerate(q.split()): a, b = map(float, z.split(',')); (k.line_to if i else k.move_to)(x + a * 56, y + b * 56)
            x += (112 + gap) if ch != 'I' else gap * .82
    k.set_source_rgb(1, 1, 1); k.set_line_width(lw); k.stroke(); return down(img(m))[..., 3] / 255
face = logo(34); a = face
edge = np.asarray(Image.fromarray((face * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(9))).astype(float) / 255; edge = np.clip(blur(edge * 255, .8) / 255 * 1.25, 0, 1)
f, c = surf(); path(c, '™', 742, 74, 58); c.set_source_rgb(1, 1, 1); c.fill(); tm = down(img(f))[..., 3] / 255
# behind: arms that turn, 32 dim colours
d = np.hypot(X - 400, (Y - 236) * 1.1); an = np.arctan2(Y - 236, X - 400) / 2 / math.pi; ix = 192 + np.floor(((an * 6 + d / 210) % 1) * 32 + B).astype(int) % 32
red = 224 + np.clip(Y / 420 * 15 + B, 0, 15.99).astype(int); ix = np.where(edge > .5, red, ix); ix = np.where(face > .5, ph((X + Y) / 420), ix); ix = np.where(tm > .5, 240 + np.clip((Y - 36) / 44 * 7 + B, 0, 7.99).astype(int), ix); save(out, 'logo7', ix[:LH].astype(np.uint8))
fix = np.concatenate([ramp((np.arange(16) + .5) / 16, ['ff6a5a', 'e01020', '7a0414']), ramp((np.arange(8) + .5) / 8, ['fff02a', 'ff3ae0'])]); save(out, 'fix7', pal32(fix))
# over it: a red light round the logo, black at its rim (the smooth edge), a bevel
A = face * 255; hi = np.clip(A - np.roll(A, (3, 3), (0, 1)), 0, 255) / 255; lo = np.clip(A - np.roll(A, (-3, -3), (0, 1)), 0, 255) / 255; o1 = np.zeros((H, W, 4)); g = blur(edge * 255, 13) / 255; g = np.clip(g * 1.1, 0, .62) * (edge < .5); vg = np.clip(np.hypot((X - 400) / 560, (Y - 236) / 330) - .35, 0, .8) * (edge < .5)
o1[..., 0] = 255; o1[..., 1] = 30; o1[..., 2] = 50; o1[..., 3] = g * 255; k = (vg > g) & (edge < .5); o1[k] = np.stack([0 * vg, 0 * vg, 0 * vg + 10, vg * 255], -1)[k]; k = hi > .02; o1[k] = np.stack([hi * 0 + 255] * 3 + [hi * 150], -1)[k]; k = lo > np.maximum(.02, hi); o1[k] = np.stack([lo * 0] * 3 + [lo * 125], -1)[k]
aa = 4 * edge * (1 - edge); k = (aa > .2) & (hi < .02) & (lo < .02); o1[k] = np.stack([aa * 0 + 40, aa * 0, aa * 0 + 8, aa * 170], -1)[k]; save(out, 'over7', argb(o1[:LH]))
# the line: stripes the other way
save(out, 'strip7', (96 + ph((X - Y) / 380)[:LT]).astype(np.uint8))
DARK = (6, 4, 16); CH = 114; RH = 40; txts = [L[0].strip(), L[1].strip()]; pad = len(L[0]) - len(L[0].rstrip()); t = txts[0] + ' ' * pad + txts[1] + ' ' * 12; cs = chars(t); pics = {' ': (None, 64, 0)}; low = {' ': (None, 64, 0)}
NARROW = {'I': 30, '.': 26, ',': 26, "'": 26, '!': 28, ':': 26, '(': 60, ')': 60, '1': 70, '-': 84, '"': 56}
for ch in cs[1:]:
    w = NARROW.get(ch, 104); f, c = surf(180, CH, 4); c.set_line_join(cairo.LINE_JOIN_MITER); c.set_line_cap(cairo.LINE_CAP_BUTT if ch not in ".,'!:?()\"" else cairo.LINE_CAP_SQUARE); c.set_miter_limit(1.6 if ch in 'MNVWXKZ7/&42' else 4)
    if ch in 'THELYRA' or ch in OPEN:
        c.translate(34, 18)
        for q in OPEN.get(ch) or tl[ch]:
            for i, z in enumerate(q.split()): a, b = map(float, z.split(',')); (c.line_to if i else c.move_to)(a * 52, min(b, 2) * 39 if ch not in 'THYRA' or b < 2.2 else 78 + 14)
    else: c.translate(34 - (52 - w / 2 if ch in NARROW else 0), 18); c.set_line_cap(cairo.LINE_CAP_SQUARE); squared(c, ch, 104, 78)
    c.set_source_rgb(1, 1, 1); c.set_line_width(28); c.stroke(); q = down(img(f), 4)[..., 3] / 255; x = np.nonzero(q.max(0) > .02)[0]; x0, x1 = max(0, x[0] - 14), min(180, x[-1] + 15); x0 &= ~1; x1 += (x1 - x0) & 1; q = q[:, x0:x1]
    hl = np.clip(q - np.roll(q, (2, 2), (0, 1)), 0, 1); gl_ = np.clip(blur(q * 255, 7) / 255, 0, 1); al = np.where(q > .5, 0, 1 - .5 * gl_); al = np.where((q > .05) & (q < .95), np.maximum(1 - q, .0), al); rgb = np.zeros(q.shape + (3,)) + DARK; al = np.where(hl > .3, .55 * hl, al); rgb = np.where((hl > .3)[..., None], 255, rgb)
    wd = argb(np.dstack([rgb, al * 255]), 0).astype(int); wd = np.where(wd == 0, 0x0001, wd); adv = w + 28 + 22; pics[ch] = (wd.astype('>u2'), adv, x0 - 20 - (0 if ch not in NARROW else int(52 - w / 2) * 0))
    r = np.stack([q[min(CH - 1, int(CH - 8 - i * 2.4))] for i in range(RH)]); r = np.dstack([r] * 1)[..., 0] if r.ndim > 2 else r; fd = (1 - np.arange(RH) / RH)[:, None]; al = 1 - r * .42 * fd - .10 * np.stack([gl_[min(CH - 1, int(CH - 8 - i * 2.4))] for i in range(RH)]) * fd; low[ch] = (argb(np.dstack([np.zeros(q.shape + (3,))[:RH] + DARK, al * 255]), 0), adv, pics[ch][2])
o += cfont(out, 'giant7', cs, pics, CH) + cfont(out, 'mirror7', cs, low, RH).replace('mirror7_h', 'mirror7_h') + carr('text7', t, cs) + '#define PLAY7 %d\n#define YEAH7 %d\n#define DARK7 0x%04X\n' % (len(txts[0]), len(txts[0]) + pad, 0xF000 | (DARK[0] * 15 // 255) << 8 | (DARK[1] * 15 // 255) << 4 | round(DARK[2] * 15 / 255)); header(hdr, o)
