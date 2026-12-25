"""What the tools of the parts share: drawing (the helpers of the sketches), letters, the machine's formats."""
import math, os, random, re, struct, sys
import cairo, numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'docs', 'sketches'))
from o57_shick import FONT, hexc, path, ball, star4
from o58_lora import rr, both, left, noise, GL
W, H = 800, 600
B8 = np.array([[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26], [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22], [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25], [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]]) / 64 + 1 / 128
def bayer(h, w): return np.tile(B8, (h // 8 + 1, w // 8 + 1))[:h, :w]
def surf(w=W, h=H, s=2):
    f = cairo.ImageSurface(cairo.FORMAT_ARGB32, w * s, h * s); c = cairo.Context(f); c.scale(s, s); c.set_line_join(cairo.LINE_JOIN_ROUND); return f, c
def img(f):                               # a surface -> RGBA, not premultiplied, floats
    f.flush(); a = np.ndarray((f.get_height(), f.get_width(), 4), np.uint8, f.get_data()).astype(float); k = a[..., 3:4]; o = np.zeros_like(a); o[..., :3] = np.where(k > 0, a[..., 2::-1] * 255 / np.maximum(k, 1), 0); o[..., 3] = a[..., 3]; return o
def down(a, s=2):                         # each s x s -> one, by the alpha
    h, w = a.shape[0] // s, a.shape[1] // s; q = a.reshape(h, s, w, s, 4); k = q[..., 3:4]; al = k.mean((1, 3)); o = np.zeros((h, w, 4)); o[..., :3] = np.where(al > 0, (q[..., :3] * k).mean((1, 3)) / np.maximum(al, 1e-6), 0); o[..., 3] = al[..., 0]; return o
def over(b, *l):                          # b: h x w x 3 or 4, floats
    b = b.copy()
    for a in l: k = a[..., 3:4] / 255; b[..., :3] = b[..., :3] * (1 - k) + a[..., :3] * k; b[..., 3:] = 255 * (1 - (1 - b[..., 3:] / 255) * (1 - k)) if b.shape[2] == 4 else b[..., 3:]
    return b
def blur(a, r):                           # each plane by itself; alpha pictures: by the alpha
    f = lambda p: np.asarray(Image.fromarray(p.astype(np.float32), 'F').filter(ImageFilter.GaussianBlur(r)) if False else Image.fromarray(np.clip(p, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))).astype(float)
    if a.ndim == 2: return f(a)
    if a.shape[2] == 3: return np.dstack([f(a[..., i]) for i in range(3)])
    k = a[..., 3]; al = f(k); return np.dstack([np.where(al > .5, f(a[..., i] * k / 255) * 255 / np.maximum(al, .5), a[..., i]) for i in range(3)] + [al])
def glow(a, r, k=1.0): g = blur(a, r); g[..., 3] = np.clip(g[..., 3] * k, 0, 255); return np.clip(g, 0, 255)
def ramp(t, cols):                        # t 0..1 (any shape) -> colours
    c = np.array([hexc(x) for x in cols]) * 255; p = np.clip(t, 0, 1) * (len(c) - 1); i = np.minimum(p.astype(int), len(c) - 2); f = (p - i)[..., None]; return c[i] * (1 - f) + c[i + 1] * f
def lin(y0, y1, *cols):
    g = cairo.LinearGradient(0, y0, 0, y1); [g.add_color_stop_rgb(i / (len(cols) - 1), *hexc(c)) for i, c in enumerate(cols)]; return g
def grid(w=W, h=H): return np.meshgrid(np.arange(w) + .5, np.arange(h) + .5)
# the machine's formats, big-endian; ordered dither
def rgb565(a):
    h, w = a.shape[:2]; d = bayer(h, w); a = np.clip(a, 0, 255); r = np.minimum(a[..., 0] * 31 / 255 + d, 31.999).astype(int); g = np.minimum(a[..., 1] * 63 / 255 + d, 63.999).astype(int); b = np.minimum(a[..., 2] * 31 / 255 + d, 31.999).astype(int); return (r << 11 | g << 5 | b).astype('>u2')
def argb(a, dither=1, solid=0):           # solid: the alpha is not dithered (never is)
    h, w = a.shape[:2]; d = np.tile(np.array([[.125, .625], [.875, .375]]), (h // 2 + 1, w // 2 + 1))[:h, :w] if dither else .5; q = [np.minimum(np.clip(a[..., i], 0, 255) * 15 / 255 + d, 15.999).astype(int) for i in range(3)]; k = np.round(np.clip(a[..., 3], 0, 255) * 15 / 255).astype(int); v = k << 12 | q[0] << 8 | q[1] << 4 | q[2]; return np.where(k == 0, 0, v).astype('>u2')
def clut(a, n=256, first=0, dither=1):    # an RGB picture -> indexes and a palette
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); p = im.quantize(n, Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE); pal = np.array(p.getpalette()[:n * 3]).reshape(-1, 3).astype(float)
    if not dither: return np.asarray(p).astype(np.uint8) + first, pal
    h, w = a.shape[:2]; sp = 9.0; x = np.clip(a + (bayer(h, w)[..., None] - .5) * sp, 0, 255).astype(np.float32); o = np.zeros((h, w), np.uint8); P = pal.astype(np.float32)
    for y in range(0, h, 20): q = x[y:y + 20].reshape(-1, 3); o[y:y + 20] = ((q[:, None] - P[None]) ** 2).sum(2).argmin(1).reshape(-1, w)
    return o + first, pal
def pal32(p): return b''.join(struct.pack('>I', int(r) << 16 | int(g) << 8 | int(b)) for r, g, b in np.clip(np.round(p), 0, 255))
def view(a, f): Image.fromarray(np.clip(a[..., :3], 0, 255).astype(np.uint8)).save(f)
# letters. face(c, ch): draws the path of a letter with its baseline at 0, 0 and gives its advance
def toy(size, font=FONT, bold=1, slant=0, skew=0, sx=1.0):
    def f(c, ch):
        c.select_font_face(font, slant, bold); c.set_font_size(size); c.save(); c.transform(cairo.Matrix(sx, 0, -skew, 1, 0, 0)); c.move_to(0, 0); c.text_path(ch); c.restore(); return c.text_extents(ch).x_advance * sx
    return f
def font(out, name, chars, face, up, dn, line=3.0, gap=1, soft=0, space=None):
    """a font of 4 bits a pixel: 0 clear, 1..7 the outline by its cover, 8..15 the face over it. chars[0] is the space. up / dn: above and below the baseline"""
    S = 4; hh = up + dn; heads, body = b'', b''; adv = {}
    for ch in chars:
        m = int(line + 2); s, c = surf(int(up * 2.6) + 2 * m, hh, S); c.translate(m + up * .4, up); a = face(c, ch); p = c.copy_path(); c.new_path(); c.append_path(p); c.set_source_rgb(1, 1, 1); c.fill()
        t, k = surf(int(up * 2.6) + 2 * m, hh, S); k.translate(m + up * .4, up); k.append_path(p); k.set_line_width(line * 2); k.stroke_preserve(); k.fill()
        F = down(img(s), S)[..., 3] / 255; L = np.maximum(down(img(t), S)[..., 3] / 255, F)
        if soft: L = np.maximum(L, np.clip(blur(L * 255, soft) / 255 * .9, 0, 1))
        ix = np.where(F > 1 / 16, np.clip(np.round(8 + F * 7), 8, 15), np.where(L > 1 / 14, np.clip(np.round(L * 7), 1, 7), 0)).astype(np.uint8)
        x = np.nonzero(ix.any(0))[0]; a = int(round(a)) + gap
        if ch == ' ' and space: a = space
        if not len(x): heads += struct.pack('>hhh', 0, a, 0); adv[ch] = a; continue
        x0, x1 = x[0], x[-1] + 1; x1 += (x1 - x0) & 1; q = np.zeros((hh, x1 - x0), np.uint8); r = ix[:, x0:x1]; q[:, :r.shape[1]] = r; assert q.shape[1] <= 256, ch
        heads += struct.pack('>hhh', q.shape[1], a, x0 - m - int(up * .4)); body += (q[:, ::2] << 4 | q[:, 1::2]).astype(np.uint8).tobytes(); adv[ch] = a
    open('%s/%s.bin' % (out, name), 'wb').write(struct.pack('>hh', len(chars), hh) + heads + body); return adv
def chars(t): return ' ' + ''.join(sorted(set(t) - {' '}))
def carr(name, t, cs):                    # a text by the numbers of its letters
    v = [cs.index(x) for x in t]; return '#define %s_LEN %d\nstatic const uint8_t %s[%s_LEN] = {%s};\n' % (name.upper(), len(v), name, name.upper(), ','.join(map(str, v)))
def save(out, name, a): open('%s/%s.bin' % (out, name), 'wb').write(a if isinstance(a, bytes) else a.astype(a.dtype.newbyteorder('>')).tobytes())
def header(f, s):
    s = '/* made by the tools: do not edit */\n' + s
    if not os.path.exists(f) or open(f).read() != s: open(f, 'w').write(s)
def squared(c, ch, w, h, gl=None):          # a letter by strokes on the grid of 0..2
    for st in (gl or GL)[ch]:
        for i, p in enumerate(st.split()): a, b = map(float, p.split(',')); (c.line_to if i else c.move_to)(a * w / 2, b * h / 2)
        if st.split()[0] == st.split()[-1]: c.close_path()

# the squared letters of the authors: what the sketches have not
GL = dict(GL, B=['0,0 1.6,0 2,.3 2,.7 1.6,1 2,1.3 2,1.7 1.6,2 0,2 0,0', '0,1 1.6,1'], C=['2,.35 2,0 0,0 0,2 2,2 2,1.65'], F=['2,0 0,0 0,2', '0,1 1.7,1'], J=['1.2,0 2,0', '1.8,0 1.8,2 0,2 0,1.4'], K=['0,0 0,2', '2,0 .7,1 2,2', '0,1 .7,1'],
    N=['0,2 0,0 .3,0 1.7,2 2,2 2,0'], P=['0,2 0,0 2,0 2,1.1 0,1.1'], Q=['0,0 2,0 2,2 0,2 0,0', '1.2,1.3 2.1,2.2'], S=['2,.3 2,0 0,0 0,1 2,1 2,2 0,2 0,1.7'], U=['0,0 0,2 2,2 2,0'], V=['0,0 0,.9 1,2 2,.9 2,0'], W=['0,0 0,2 .3,2 1,1.1 1.7,2 2,2 2,0'],
    X=['0,0 0,.25 2,1.75 2,2', '2,0 2,.25 0,1.75 0,2'], Z=['0,.3 0,0 2,0 2,.4 0,1.6 0,2 2,2'], **{'Ł': ['.35,0 .35,2 2,2', '0,1.25 1.1,.75'], '0': ['0,0 2,0 2,2 0,2 0,0', '1.3,.8 .7,1.2'], '1': ['.4,.35 1,0 1,2', '.4,2 1.6,2'], '2': ['0,.3 0,0 2,0 2,1 0,1 0,2 2,2'], '3': ['0,0 2,0 2,2 0,2', '.6,1 2,1'],
    '4': ['0,0 0,1.2 2,1.2', '1.5,.4 1.5,2'], '5': ['2,0 0,0 0,1 2,1 2,2 0,2'], '6': ['2,0 0,0 0,2 2,2 2,1 0,1'], '7': ['0,0 2,0 2,.3 .9,1.2 .9,2'], '8': ['0,0 2,0 2,2 0,2 0,0', '0,1 2,1'], '9': ['2,1 0,1 0,0 2,0 2,2 0,2'], '-': ['.4,1 1.6,1'], '+': ['.4,1 1.6,1', '1,.4 1,1.6'], 'x': ['.45,.45 1.55,1.55', '1.55,.45 .45,1.55'],
    '.': ['.95,1.95 1.05,1.95'], ',': ['1.05,1.8 .85,2.25'], '(': ['1.5,0 .8,.5 .8,1.5 1.5,2'], ')': ['.5,0 1.2,.5 1.2,1.5 .5,2'], '"': ['.6,0 .6,.45', '1.4,0 1.4,.45'], "'": ['1,0 1,.45'], '!': ['1,0 1,1.3', '1,1.95 1,2'], '?': ['0,.3 0,0 2,0 2,1 1,1 1,1.35', '1,1.95 1,2'], ':': ['1,.6 1,.7', '1,1.5 1,1.6'], '/': ['1.8,0 .2,2'], '&': ['2,2 .4,.5 .4,0 1.4,0 1.4,.5 0,1.4 0,2 1.2,2 2,1.2']})
def cfont(out, name, cs, pics, h):        # letters in their own colours: {letter: (h x w x 4, advance, shift)}; their sizes -> a C table
    v, body = [], b''
    for ch in cs:
        if pics.get(ch) is None or pics[ch][0] is None: v += [0, pics[ch][1] if ch in pics else 0, 0]; continue
        a, adv, dx = pics[ch]; assert a.shape[0] == h and a.shape[1] % 2 == 0; v += [a.shape[1], adv, dx]; body += (a.astype('>u2') if a.ndim == 2 else argb(a)).tobytes()
    save(out, name, body); return 'static const int16_t %s_h[] = {%d,%d,%s};\n' % (name, len(cs), h, ','.join(map(str, v)))
def trim(a):                              # the columns that are not clear: (picture of an even width, first column)
    x = np.nonzero(a[..., 3].max(0) > 8)[0]; x0, x1 = x[0], x[-1] + 1; x1 += (x1 - x0) & 1; q = np.zeros((a.shape[0], x1 - x0, 4)); r = a[:, x0:x1]; q[:, :r.shape[1]] = r; return q, int(x0)
