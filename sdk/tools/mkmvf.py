#!/usr/bin/env python3
"""О4.6: a TrueType font at one size -> a Malvina font file (.mvf) for /disk/System/Fonts (docs/OS-API.md 47).

  mkmvf.py <font.ttf> <px> <family> <style> <out.mvf>      style: Regular | Bold | Italic | BoldItalic
  mkmvf.py --set <out dir>                                  the system set (approved 2026-12-05)

Glyphs are drawn as the approved sketch draws them (docs/sketches/o4_fonts.py): FreeType through PIL,
getbbox / round(getlength), coverage cut to A4 by (v * 15 + 127) // 255. The characters: those of the list
below that the font's cmap has. File (big-endian):
  64-byte header: "MVF1", u16 version 1, flags (1 bold, 2 italic), px, s16 ascent, descent, line,
  max_adv, u16 n, aw, ah, u32 abytes, reserved, char family[32]
  n x 20-byte glyphs by code point: u32 cp, s16 adv, bx, by (from the baseline), u16 w, h, ax, ay, pad
  the atlas: A4, ah rows of (aw + 1) // 2 bytes, the left pixel in the high nibble; ax is even.
"""
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

CHARS = (list(range(0x20, 0x7F)) + list(range(0xA0, 0x180)) + list(range(0x400, 0x460)) + [0x490, 0x491]
         + list(range(0x2010, 0x2028)) + [0x2030, 0x2039, 0x203A, 0x20AC, 0x2116, 0x2122]
         + list(range(0x2190, 0x2196)) + [0x2212, 0x221E, 0x2260, 0x2264, 0x2265]
         + [0x3C0, 0x221A, 0x2B8, 0x2E3, 0x2082]   # Б1.1, the Calculator: π √ ʸ ˣ ₂
         + list(range(0x2500, 0x25A0)) + [0xFFFD])
FLAGS = {'Regular': 0, 'Bold': 1, 'Italic': 2, 'BoldItalic': 3}
AW = 512

L = '/usr/share/fonts/truetype/liberation/'
SET = [('Liberation Sans', 'LiberationSans', s, L + 'LiberationSans-%s.ttf' % s, px)
       for s in ('Regular', 'Bold', 'Italic') for px in (10, 11, 12, 13, 14, 16, 18, 20, 24)] \
    + [('Liberation Mono', 'LiberationMono', s, L + 'LiberationMono-%s.ttf' % s, px) for s in ('Regular', 'Bold') for px in (13, 16)]


def cmap(path):
    """the code points the font maps (cmap formats 4 and 12)"""
    d = open(path, 'rb').read()
    n = struct.unpack('>H', d[4:6])[0]
    off = None
    for i in range(n):
        tag, _, o, _ = struct.unpack('>4sIII', d[12 + 16 * i:28 + 16 * i])
        if tag == b'cmap':
            off = o
    cps = set()
    for i in range(struct.unpack('>H', d[off + 2:off + 4])[0]):
        pid, eid, o = struct.unpack('>HHI', d[off + 4 + 8 * i:off + 12 + 8 * i])
        t = off + o
        fmt = struct.unpack('>H', d[t:t + 2])[0]
        if fmt == 4 and pid in (0, 3):
            seg = struct.unpack('>H', d[t + 6:t + 8])[0] // 2
            ends = struct.unpack('>%dH' % seg, d[t + 14:t + 14 + 2 * seg])
            starts = struct.unpack('>%dH' % seg, d[t + 16 + 2 * seg:t + 16 + 4 * seg])
            deltas = struct.unpack('>%dh' % seg, d[t + 16 + 4 * seg:t + 16 + 6 * seg])
            ro = t + 16 + 6 * seg
            ranges = struct.unpack('>%dH' % seg, d[ro:ro + 2 * seg])
            for k in range(seg):
                for c in range(starts[k], ends[k] + 1):
                    if c == 0xFFFF:
                        continue
                    if ranges[k] == 0:
                        g = (c + deltas[k]) & 0xFFFF
                    else:
                        a = ro + 2 * k + ranges[k] + 2 * (c - starts[k])
                        g = struct.unpack('>H', d[a:a + 2])[0]
                        g = (g + deltas[k]) & 0xFFFF if g else 0
                    if g:
                        cps.add(c)
        elif fmt == 12:
            ng = struct.unpack('>I', d[t + 12:t + 16])[0]
            for k in range(ng):
                s, e, g = struct.unpack('>III', d[t + 16 + 12 * k:t + 28 + 12 * k])
                cps.update(c for c in range(s, e + 1) if g + c - s)
    return cps


def make(ttf, px, family, style, out):
    font = ImageFont.truetype(ttf, px)
    ascent, descent = font.getmetrics()
    have = cmap(ttf)
    glyphs = []
    for cp in sorted(set(CHARS) & have):
        ch = chr(cp)
        adv = round(font.getlength(ch))
        box = font.getbbox(ch)
        w, h = max(0, box[2] - box[0]), max(0, box[3] - box[1])
        a4 = None
        if w and h:
            im = Image.new('L', (w, h), 0)
            ImageDraw.Draw(im).text((-box[0], -box[1]), ch, font=font, fill=255)
            p = im.load()
            a4 = [[(p[x, y] * 15 + 127) // 255 for x in range(w)] for y in range(h)]
            if not any(any(r) for r in a4):
                a4, w, h = None, 0, 0
        else:
            w = h = 0
        glyphs.append([cp, adv, box[0], box[1] - ascent, w, h, 0, 0, a4])
    # shelves, tallest first; each glyph from an even column
    order = sorted((g for g in glyphs if g[8]), key=lambda g: (-g[5], g[0]))
    x = y = sh = 0
    for g in order:
        w = g[4] + (g[4] & 1)
        if x + w > AW:
            x, y, sh = 0, y + sh, 0
        g[6], g[7] = x, y
        x += w
        sh = max(sh, g[5])
    ah = max(1, y + sh)
    stride = (AW + 1) // 2
    atlas = [[0] * (stride * 2) for _ in range(ah)]
    for g in order:
        for j, row in enumerate(g[8]):
            atlas[g[7] + j][g[6]:g[6] + g[4]] = row
    data = bytearray()
    for row in atlas:
        for i in range(0, len(row), 2):
            data.append(row[i] << 4 | row[i + 1])
    head = struct.pack('>4sHHHhhhhHHHII32s', b'MVF1', 1, FLAGS[style], px, ascent, descent, ascent + descent,
                       max(g[1] for g in glyphs), len(glyphs), AW, ah, len(data), 0, family.encode()[:31])
    assert len(head) == 64
    body = b''.join(struct.pack('>IhhhHHHHH', g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], 0) for g in glyphs)
    with open(out, 'wb') as f:
        f.write(head + body + bytes(data))
    return len(glyphs), len(head) + len(body) + len(data), len(data)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--set':
        tot = 0
        for family, fname, style, ttf, px in SET:
            name = fname + ('' if style == 'Regular' else '-' + style) + '-%d.mvf' % px
            n, size, atlas = make(ttf, px, family, style, os.path.join(sys.argv[2], name))
            tot += atlas
            print('%-32s %3d glyphs %6d bytes, atlas %6d' % (name, n, size, atlas))
        print('atlases: %d bytes of video memory' % tot)
    elif len(sys.argv) == 6:
        print(make(sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4], sys.argv[5]))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
