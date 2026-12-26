#!/usr/bin/env python3
"""The demo's pictures -> build/art.c: the Spectrum screen (6912 bytes) from Malvina's portrait, the 8 x 8 font,
the logo (CLUT8 rows) and the scroller's glyphs (4 bits a pixel). Usage: mkart.py outdir
Fonts: Liberation Sans Bold (OFL) of the host; the output is made at build time and kept in art/art.c."""
import os, re, sys
import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__))
out = sys.argv[1]
BOLD = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
ZX = np.array([[(c >> 1 & 1) * v, (c >> 2 & 1) * v, (c & 1) * v] for v in (0xD0, 0xFF) for c in range(8)], float)

# ---------------------------------------------------------------- the Spectrum screen
CROP = (450, 157, 926, 514)                     # of ideas/boot-gpt.png (4 : 3)
def zx_screen():
    im = Image.open(HERE + '/../../docs/sketches/ideas/boot-gpt.png').convert('RGB')
    im = im.crop(CROP).resize((256, 192), Image.LANCZOS)
    im = ImageEnhance.Color(ImageEnhance.Contrast(im).enhance(1.25)).enhance(1.35)
    a = np.asarray(im, float)
    lum = a.mean(axis=2)
    k = np.clip((lum - 165) / 40, 0, 1)[..., None] * 0.75
    a = a + (255 - a) * k                       # the skin and the bow: white, no grey cells
    a[lum < 62] *= 0.25                         # the dark ground: black
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 0.47
    a[150:, 220:] = 0                           # the picture's wave in the corner
    th = np.tile(bayer, (2, 2))
    scr = bytearray(6912)
    show = np.zeros((192, 256, 3))
    w = np.array([0.35, 0.5, 0.25])
    for cy in range(24):
        for cx in range(32):
            c = a[cy*8:cy*8+8, cx*8:cx*8+8]
            best = None
            for br in (0, 8):
                for p in range(8):
                    for i in range(p):
                        P, I = ZX[br + p], ZX[br + i]
                        d = I - P
                        t = np.clip(((c - P) * d * w).sum(axis=2) / max((d * d * w).sum(), 1), 0, 1)
                        mean = P + t[..., None] * d            # what the eye mixes
                        e = (((mean - c) ** 2) * w).sum() + 0.14 * ((t * (1 - t))[..., None] * d * d * w).sum()
                        if best is None or e < best[0]:
                            best = (e, br, p, i, t)
            _, br, p, i, t = best
            bits = t > 0.5 + th * 0.8
            scr[6144 + cy*32 + cx] = (64 if br else 0) | p << 3 | i
            for r in range(8):
                y = cy*8 + r
                scr[(y & 0xC0) << 5 | (y & 7) << 8 | (y & 0x38) << 2 | cx] = int(''.join('1' if b else '0' for b in bits[r]), 2)
            show[cy*8:cy*8+8, cx*8:cx*8+8] = np.where(bits[..., None], ZX[br + i], ZX[br + p])
    Image.fromarray(show.astype('uint8')).resize((512, 384), Image.NEAREST).save(out + '/zx.png')
    return bytes(scr)

# ---------------------------------------------------------------- letters: 1 ground, then outline, face, light, shade
def letters(text, size, h, base, pad, first):
    f = ImageFont.truetype(BOLD, size)
    w = int(f.getlength(text)) + 2 * pad
    m = Image.new('L', (w, h), 0)
    ImageDraw.Draw(m).text((pad, base), text, font=f, fill=255, anchor='ls')
    face = np.asarray(m) > 127
    edge = np.asarray(Image.fromarray(face).convert('L').filter(ImageFilter.MaxFilter(7))) > 0
    def moved(dx, dy):
        r = np.zeros_like(face)
        ys, xs = np.nonzero(face)
        ok = (ys + dy >= 0) & (ys + dy < h) & (xs + dx >= 0) & (xs + dx < w)
        r[ys[ok] + dy, xs[ok] + dx] = True
        return r
    b = max(2, size // 22)
    px = np.ones((h, w), np.uint8)
    px[edge] = first
    px[face] = first + 1
    px[face & ~moved(b, b)] = first + 2          # light from the top left
    if size > 80: px[face & ~moved(-b, -b) & moved(b, b)] = first + 3
    return px

TEXT = ("ПРИВЕТ!   ЭТО МАЛЬВИНА: 68000, 25 МГЦ, 800×600 — И НИ ОДНОГО ЛИШНЕГО ТАКТА.   ПОЛОСЫ РИСУЕТ НЕ ПРОЦЕССОР И НЕ БЛИТТЕР, "
        "А ПАЛИТРА: 8 НОВЫХ ЦВЕТОВ НА КАЖДОЙ СТРОКЕ, А В СТРОКЕ ВСЕГО 660 ТАКТОВ.   ЛОГОТИП ТЕМ ВРЕМЕНЕМ КАЧАЕТ БЛИТТЕР: "
        "112 КОПИЙ ЗА КАДР.   А ЭТА НАДПИСЬ НЕ СТОИТ НИЧЕГО — ОДИН РЕГИСТР В КАДР...   ESC — ОБРАТНО В МАЛЬВИНУ.",
        "HELLO!   THIS IS MALVINA: 68000, 25 MHZ, 800×600 — AND NO CLOCK TO SPARE.   THE BARS ARE DRAWN NOT BY THE CPU, NOT BY THE BLITTER, "
        "BUT BY THE PALETTE: 8 NEW COLOURS ON EVERY LINE, A LINE IS ONLY 660 CLOCKS.   MEANWHILE THE BLITTER ROCKS THE LOGO: "
        "112 COPIES A FRAME.   AND THIS TEXT COSTS NOTHING — ONE REGISTER A FRAME...   ESC — BACK TO MALVINA.")
SCROLL = 3135 * 4 + 32                          # part 2 (art/song.h BARS_FRAMES), 4 pixels a frame
SH = 64
def main():
    scr = zx_screen()
    src = open(HERE + '/../art/font8x8_basic.h').read()
    rows = re.findall(r'\{((?:\s*0x[0-9A-Fa-f]{2},?){8})\s*\}', src)
    assert len(rows) == 128
    f8 = [[int('{:08b}'.format(int(v, 16))[::-1], 2) for v in re.findall(r'0x([0-9A-Fa-f]{2})', r)] for r in rows]
    logo = letters('MALVINA', 132, 112, 103, 10, 2)
    if logo.shape[1] & 1: logo = np.pad(logo, ((0, 0), (0, 1)), constant_values=1)
    chars = sorted(set(''.join(TEXT)))
    gl = [letters(c, 56, SH, 50, 4, 6) for c in chars]
    c = ['/* made by tools/mkart.py: do not edit */', '#include <stdint.h>', '#include "art.h"']
    def arr(name, data, t='uint8_t'):
        c.append('const %s %s[%d] = {' % (t, name, len(data)))
        for k in range(0, len(data), 32): c.append(','.join(str(int(v)) for v in data[k:k+32]) + ',')
        c.append('};')
    arr('art_zx', scr)
    arr('art_font8', [v for r in f8 for v in r])
    arr('art_logo', logo.flatten())
    off, data = [0], []
    for g in gl:
        g = np.pad(g, ((0, 0), (0, g.shape[1] & 1)), constant_values=1)
        data += list((g[:, 0::2] << 4 | g[:, 1::2]).flatten())
        off.append(len(data))
    arr('art_glyph', data)
    arr('art_gofs', off, 'uint32_t')
    arr('art_gw', [g.shape[1] + (g.shape[1] & 1) for g in gl])
    arr('art_text', [chars.index(ch) for t in TEXT for ch in t])        # Russian, then English
    arr('art_text_n', [len(t) for t in TEXT], 'uint16_t')
    wide = {ch: g.shape[1] + (g.shape[1] & 1) - 2 * 4 + 2 for ch, g in zip(chars, gl)}
    for t in TEXT:
        n = sum(wide[ch] for ch in t) + 800
        print('scroller: %d pixels of text, the part shows %d' % (n, SCROLL))
        assert SCROLL - 700 < n <= SCROLL       # it goes off just before the last bar; a little early: an empty line till then
    open(out + '/art.c', 'w').write('\n'.join(c) + '\n')
    open(out + '/art.h', 'w').write('''/* made by tools/mkart.py: do not edit */
#include <stdint.h>
#define LOGO_W %d
#define LOGO_H %d
#define GLYPH_H %d          /* 4 bits a pixel, art_gw wide; a glyph's box overlaps the next by GLYPH_PAD * 2 - 2 */
#define GLYPH_PAD 4
extern const uint8_t art_zx[6912], art_font8[1024], art_logo[], art_glyph[], art_gw[], art_text[];
extern const uint32_t art_gofs[];
extern const uint16_t art_text_n[2];     /* letters: Russian, then English */
''' % (logo.shape[1], logo.shape[0], SH))
    pal = np.array([[0,0,0],[20,30,60],[0,0,0],[90,150,255],[220,235,255],[40,70,160],[0,0,0],[255,170,60],[255,240,190]], np.uint8)
    strip = np.concatenate([gl[chars.index(ch)] for ch in TEXT[0][:22]], axis=1)[:, :800]
    sheet = np.full((200, 800), 1, np.uint8)
    sheet[4:116, 20:20+logo.shape[1]] = logo
    sheet[130:194, :strip.shape[1]] = strip
    Image.fromarray(pal[sheet]).save(out + '/letters.png')
    print('logo', logo.shape, 'glyphs', len(chars), 'text', [len(t) for t in TEXT], 'bytes', logo.size + len(data) + 7000)
main()
