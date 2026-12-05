#!/usr/bin/env python3
"""О4.6 o4font: the frame the machine drew, against the same strings drawn here from the font files.

  fontcheck.py <frame.png> <run output> <fonts dir>

The run says every fill ("FONTFILL x y w h argb") and every string ("FONTTEXT family style px x y argb
clip_x clip_y clip_w clip_h advance hex-bytes"). Here: the glyphs from the committed .mvf files, read by
this script's own parser (not by the C code); UTF-8 read as mv_text reads it (a broken byte: U+FFFD); a
character the file has not: '?'; the clip with a glyph's first column made even (a column more cut); the
blitter's GLYPH mix (docs/HW.md) into RGB565. The whole 800x600 frame must be the same, pixel by pixel
(compared as RGB565), and every advance. The files against the host's TrueType: run.sh, apart."""
import os
import struct
import sys
import numpy as np
from PIL import Image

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


def main():
    shot, run, fdir = sys.argv[1], sys.argv[2], sys.argv[3]
    ref = np.zeros((600, 800, 3), np.int32)            # RGB565 planes: r5 g6 b5
    wrong_adv, n = [], 0
    for ln in open(run, encoding='utf-8', errors='replace'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'FONTFILL':
            x, y, w, h = map(int, p[1:5])
            c = int(p[5], 16)
            ref[y:y + h, x:x + w] = ((c >> 16 & 255) >> 3, (c >> 8 & 255) >> 2, (c & 255) >> 3)
        elif p[0] == 'FONTTEXT':
            n += 1
            fam, style, px, x, y = p[1], p[2], int(p[3]), int(p[4]), int(p[5])
            c = int(p[6], 16)
            cx, cy, cw, ch = map(int, p[7:11])
            adv_said = int(p[11])
            raw = bytes.fromhex(p[12]) if len(p) > 12 else b''
            fk = font(fdir, fam, style, px)
            ca, cr, cg, cb = c >> 24, c >> 16 & 255, c >> 8 & 255, c & 255
            x0 = x
            for cp in utf8(raw):
                if cp not in fk:
                    cp = ord('?')
                adv, bx, by, a4 = fk[cp]
                gx, gy = x + bx, y + by
                x += adv
                if a4 is None:
                    continue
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
                    continue
                if sx & 1:                                 # a source column must start a byte
                    sx += 1
                    dx += 1
                    ww -= 1
                    if ww <= 0:
                        continue
                a = a4[sy:sy + hh, sx:sx + ww]
                al = (a * 17 * a256(ca)) >> 8
                k = a256(al)
                d = ref[dy:dy + hh, dx:dx + ww]
                r, g, b = ex(d)
                m = a > 0
                nr = (cr * k + r * (256 - k)) >> 8
                ng = (cg * k + g * (256 - k)) >> 8
                nb = (cb * k + b * (256 - k)) >> 8
                d[..., 0] = np.where(m, nr >> 3, d[..., 0])
                d[..., 1] = np.where(m, ng >> 2, d[..., 1])
                d[..., 2] = np.where(m, nb >> 3, d[..., 2])
            if x - x0 != adv_said:
                wrong_adv.append('%s %s %d "%s": %d, here %d' % (fam, style, px, raw.decode('utf-8', 'replace'), adv_said, x - x0))
    if not n:
        print('fontcheck: no FONTTEXT lines')
        sys.exit(1)
    if not os.path.exists(shot):
        print('fontcheck: no frame', shot)
        sys.exit(1)
    im = np.asarray(Image.open(shot).convert('RGB')).astype(np.int32)[:600, :800]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
    diff = np.any(got != ref, axis=2)
    bad = int(diff.sum())
    for w in wrong_adv:
        print('fontcheck: advance', w)
    if bad:
        ys, xs = np.nonzero(diff)
        print('fontcheck: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d'
              % (bad, xs[0], ys[0], tuple(got[ys[0], xs[0]]), tuple(ref[ys[0], xs[0]]), ys.min(), ys.max()))
        Image.fromarray(((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8)))).save(os.path.join(os.path.dirname(shot), 'font_ref.png'))
    if bad or wrong_adv:
        sys.exit(1)
    print('fontcheck: %d strings, the frame the same as drawn here from the font files, pixel by pixel; the advances the same' % n)


if __name__ == '__main__':
    main()
