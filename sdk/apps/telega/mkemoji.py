#!/usr/bin/env python3
"""О72.3: the emoji of «Телега»: emoji.bin from the PC's Noto Color Emoji (OFL 1.1, Google), once; committed: no build needs the font.

  mkemoji.py [NotoColorEmoji.ttf] [--sheet out.png]

emoji.bin, big-endian: u16 n; n x u16 the code points, sorted: below 0x10000 as they are, others less 0x10000 (they do not meet: checked);
n x (16 x u16 ARGB4444, the first one clear; 128 bytes: 16 x 16 pixels of 4 bits). A skin's tones, flags and what is joined of several are
not here (tl_emoji leaves them out)."""
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../../tools'))
from mkmvf import cmap   # noqa: E402

args = [a for a in sys.argv[1:] if not a.startswith('--')]
SHEET = args.pop() if '--sheet' in sys.argv else None
FONT = args[0] if args else '/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf'
f = ImageFont.truetype(FONT, 109)
out, small = [], []
for cp in sorted(cmap(FONT)):
    if cp < 0x2100 or 0x1F1E6 <= cp <= 0x1F1FF or 0x1F3FB <= cp <= 0x1F3FF or 0x2190 <= cp <= 0x2195 or 0x2500 <= cp < 0x25A0 or 0xE000 <= cp < 0x10000 or cp >= 0x20000 or cp in (0x2122, 0x20E3):
        continue
    im = Image.new('RGBA', (136, 128), (0, 0, 0, 0))
    ImageDraw.Draw(im).text((0, 0), chr(cp), font=f, embedded_color=True)
    box = im.getchannel('A').getbbox()
    if not box:
        continue
    im = im.crop(box)
    side = max(im.size)
    sq = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    sq.paste(im, ((side - im.width) // 2, (side - im.height) // 2))
    sq = sq.convert('RGBa').resize((16, 16), Image.LANCZOS).convert('RGBA')
    px = [tuple((v * 15 + 127) // 255 for v in p) for p in sq.getdata()]
    px = [p if p[3] else (0, 0, 0, 0) for p in px]
    seen = Image.new('RGBA', (16, 16))
    seen.putdata([tuple(v * 17 for v in p) for p in px])
    q = seen.quantize(15, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    pal = q.getpalette('RGBA')
    pal = [tuple(pal[4 * i:4 * i + 4]) for i in range(15)] if len(pal) >= 60 else [tuple(pal[i:i + 4]) for i in range(0, len(pal), 4)] + [(0, 0, 0, 0)] * (15 - len(pal) // 4)
    idx = [0 if not p[3] else 1 + i for p, i in zip(px, q.getdata())]
    c16 = [0] + [((a * 15 + 127) // 255) << 12 | ((r * 15 + 127) // 255) << 8 | ((g * 15 + 127) // 255) << 4 | (b * 15 + 127) // 255 for r, g, b, a in pal]
    out.append((cp & 0xFFFF, struct.pack('>16H', *c16) + bytes(idx[i] << 4 | idx[i + 1] for i in range(0, 256, 2))))
    small.append((cp, seen))
out.sort()
assert len({k for k, _ in out}) == len(out), 'two of them meet'
with open(os.path.join(HERE, 'emoji.bin'), 'wb') as o:
    o.write(struct.pack('>H', len(out)) + b''.join(struct.pack('>H', k) for k, _ in out) + b''.join(b for _, b in out))
print('%d emoji, %d bytes' % (len(out), os.path.getsize(os.path.join(HERE, 'emoji.bin'))))
if SHEET:
    data = open(os.path.join(HERE, 'emoji.bin'), 'rb').read()
    s = Image.new('RGB', (48 * 20, (len(out) // 48 + 1) * 20), (255, 255, 255))
    for i, (k, b) in enumerate(out):
        c = struct.unpack('>16H', b[:32])
        g = Image.new('RGBA', (16, 16))
        g.putdata([((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, (v >> 12) * 17) for x in b[32:] for v in (c[x >> 4], c[x & 15])])
        s.paste(g, (i % 48 * 20 + 2, i // 48 * 20 + 2), g)
    s.save(SHEET)
