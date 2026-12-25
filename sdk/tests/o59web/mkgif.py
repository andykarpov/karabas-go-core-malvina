"""О59 o59web: gif.h for webhost.c: GIF files by PIL (the LZW, the tables, transparent, interlaced) and their pixels, RGB565; 0x1234 where nothing is."""
import io
import random
import sys

from PIL import Image

random.seed(59)
BG = 0x1234


def c565(p):
    return (p[0] & 0xF8) << 8 | (p[1] & 0xFC) << 3 | p[2] >> 3


def one(name, w, h, colours, clear=None, interlace=0, noise=False):
    im = Image.new('P', (w, h))
    pal = [random.randrange(256) for _ in range(3 * colours)]
    im.putpalette(pal)
    px = [random.randrange(colours) if noise else (x * x // 7 + y * 3) // 5 % colours for y in range(h) for x in range(w)]
    im.putdata(px)
    f = io.BytesIO()
    kw = {} if clear is None else {'transparency': clear}
    im.save(f, 'GIF', interlace=interlace, optimize=False, **kw)
    b = f.getvalue()
    want = [BG if v == clear else c565(pal[3 * v:3 * v + 3]) for v in px]
    print('static const uint8_t %s_b[] = {%s};' % (name, ','.join(map(str, b))))
    print('static const uint16_t %s_p[] = {%s};' % (name, ','.join(map(str, want))))
    return '{ "gif: %s", %s_b, %d, %d, %d, %s_p },' % (name, name, len(b), w, h, name)


rows = [one('two', 9, 5, 2), one('clear', 40, 21, 16, clear=3), one('interlaced', 33, 29, 16, interlace=1), one('full', 130, 90, 256, noise=True)]
print('static const struct { const char *name; const uint8_t *b; uint32_t n; int w, h; const uint16_t *px; } GIFS[] = {\n%s\n};' % '\n'.join(rows))
sys.stdout.flush()
