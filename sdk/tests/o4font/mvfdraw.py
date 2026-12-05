"""О4.6 / О4.7: the committed .mvf fonts read by a parser of their own (not the C code) and drawn into an
RGB565 frame as the blitter does (docs/HW.md GLYPH): fontcheck.py, ../o4deco/decocheck.py."""
import os
import struct
import numpy as np

fonts = {}


def font(dirn, family, style, px):
    k = (family, style, px)
    if k not in fonts:
        d = open(os.path.join(dirn, '%s%s-%d.mvf' % (family, '' if style == 'Regular' else '-' + style, px)), 'rb').read()
        magic, ver, flags, fpx, asc, desc, line, madv, n, aw, ah, abytes, _, fam = struct.unpack('>4sHHHhhhhHHHII32s', d[:64])
        assert magic == b'MVF1' and ver == 1 and fpx == px
        stride = (aw + 1) // 2
        raw = np.frombuffer(d[64 + 20 * n:64 + 20 * n + abytes], np.uint8).reshape(ah, stride).astype(np.int32)
        atlas = np.zeros((ah, stride * 2), np.int32)
        atlas[:, 0::2] = raw >> 4
        atlas[:, 1::2] = raw & 15
        glyphs = {}
        for i in range(n):
            cp, adv, bx, by, w, h, ax, ay, _ = struct.unpack('>IhhhHHHHH', d[64 + 20 * i:84 + 20 * i])
            glyphs[cp] = (adv, bx, by, atlas[ay:ay + h, ax:ax + w] if w and h else None)
        fonts[k] = glyphs
    return fonts[k]


def utf8(b):
    """as mv_text reads it: a broken byte is U+FFFD"""
    i, out = 0, []
    while i < len(b):
        c = b[i]
        more = 0 if c < 0x80 else 1 if c & 0xE0 == 0xC0 else 2 if c & 0xF0 == 0xE0 else 3 if c & 0xF8 == 0xF0 else -1
        if more < 0 or i + 1 + more > len(b) or any(b[i + 1 + k] & 0xC0 != 0x80 for k in range(more)):
            out.append(0xFFFD)
            i += 1
            continue
        c &= (0x3F >> more) if more else 0x7F
        for k in range(more):
            c = c << 6 | b[i + 1 + k] & 0x3F
        out.append(c)
        i += 1 + more
    return out


def a256(a):
    return a + (a >> 7)


def ex(v):
    """RGB565 planes -> 8 bits, as the blitter reads the destination"""
    return v[..., 0] << 3 | v[..., 0] >> 2, v[..., 1] << 2 | v[..., 1] >> 4, v[..., 2] << 3 | v[..., 2] >> 2


def fill(ref, x, y, w, h, c):
    ref[max(y, 0):max(y + h, 0), max(x, 0):max(x + w, 0)] = ((c >> 16 & 255) >> 3, (c >> 8 & 255) >> 2, (c & 255) >> 3)


def mask(ref, a4, gx, gy, c, clip):
    """an A4 mask at (gx, gy) in colour c (ARGB), clipped (x, y, w, h); a source column starts a byte"""
    cx, cy, cw, ch = clip
    h, w = a4.shape
    dx, dy, sx, sy = gx, gy, 0, 0
    if dx < cx:
        sx = cx - dx
        dx = cx
    if dy < cy:
        sy = cy - dy
        dy = cy
    ww = min(w - sx, cx + cw - dx)
    hh = min(h - sy, cy + ch - dy)
    if ww <= 0 or hh <= 0:
        return
    if sx & 1:
        sx += 1
        dx += 1
        ww -= 1
        if ww <= 0:
            return
    ca, cr, cg, cb = c >> 24, c >> 16 & 255, c >> 8 & 255, c & 255
    a = a4[sy:sy + hh, sx:sx + ww]
    al = (a * 17 * a256(ca)) >> 8
    k = a256(al)
    d = ref[dy:dy + hh, dx:dx + ww]
    r, g, b = ex(d)
    m = a > 0
    d[..., 0] = np.where(m, (cr * k + r * (256 - k)) >> 11, d[..., 0])
    d[..., 1] = np.where(m, (cg * k + g * (256 - k)) >> 10, d[..., 1])
    d[..., 2] = np.where(m, (cb * k + b * (256 - k)) >> 11, d[..., 2])


def text(ref, glyphs, x, y, raw, c, clip):
    """the string's bytes from (x, y = the baseline); a character the font has not: '?'; the advance"""
    x0 = x
    for cp in utf8(raw):
        if cp not in glyphs:
            cp = ord('?')
        adv, bx, by, a4 = glyphs[cp]
        if a4 is not None:
            mask(ref, a4, x + bx, y + by, c, clip)
        x += adv
    return x - x0


def fit(glyphs, raw, width):
    """mv_text_fit: the bytes of the longest start no wider than width"""
    w = i = 0
    for cp in utf8(raw):
        n = 1
        b = raw[i]
        if b >= 0xC0 and cp != 0xFFFD:
            n = 2 if b < 0xE0 else 3 if b < 0xF0 else 4
        g = glyphs.get(cp, glyphs.get(ord('?')))
        if w + g[0] > width:
            break
        w += g[0]
        i += n
    return i
