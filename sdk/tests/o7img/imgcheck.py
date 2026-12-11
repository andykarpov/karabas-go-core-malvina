#!/usr/bin/env python3
"""О7.3 o7img: the test's pictures (make) and the check of what Malvina loaded (check), OS-API 65.

  imgcheck.py make <dir> [--cost]          the files, cases.txt (--cost: + 1024 x 640 pictures for the time)
  imgcheck.py check <dir> <out dir> <log> <tjref>

Our own BMP and PNG writers (every kind the correction names, five PNG filters, stored / fixed / dynamic blocks, IDAT
split, broken files); JPEG by PIL, its reference the same TJpgDec built on the PC (tjref). The expected result is the
correction's rule done here: the source as 8-bit RGBA, reduced by the centre rule (sums rounded to the nearest), alpha
over white (rounded) for RGB565, the low bits dropped."""
import os
import random
import struct
import subprocess
import sys
import zlib

import numpy as np

RGB565, ARGB4444, CLUT8 = 0, 2, 1
EINVAL, ENOENT, ENOSYS, EINTR, EIO = -22, -2, -88, -4, -5


# ---------------------------------------------------------------- the rule (OS-API 65)
def fit(w, h, mw, mh):
    mw = mw if 0 < mw < 2047 else 2047
    mh = mh if 0 < mh < 2047 else 2047
    if w <= mw and h <= mh:
        return w, h
    if w * mh >= h * mw:
        return mw, max(1, (h * mw + w // 2) // w)
    return max(1, (w * mh + h // 2) // h), mh


def rows_order(sh, oh, src_order):
    """the result rows in the order they are written (a source row order given)"""
    out = []
    for y in src_order:
        oy = (2 * y + 1) * oh // (2 * sh)
        if not out or out[-1] != oy:
            out.append(oy)
    return out


def model(src, ow, oh, fmt):
    """src: h x w x 4 uint8 (RGBA); -> oh x ow uint16"""
    sh, sw = src.shape[:2]
    if (sw, sh) != (ow, oh):
        xm = (2 * np.arange(sw) + 1) * ow // (2 * sw)
        ym = (2 * np.arange(sh) + 1) * oh // (2 * sh)
        acc = np.zeros((oh, ow, 4), np.int64)
        cnt = np.zeros((oh, ow), np.int64)
        np.add.at(acc, (ym[:, None], xm[None, :]), src.astype(np.int64))
        np.add.at(cnt, (ym[:, None], xm[None, :]), 1)
        c = cnt[:, :, None]
        p = ((acc + c // 2) // c).astype(np.int64)
    else:
        p = src.astype(np.int64)
    r, g, b, a = p[..., 0], p[..., 1], p[..., 2], p[..., 3]
    if fmt == RGB565:
        def bl(c):
            return np.where(a == 255, c, (c * a + 255 * (255 - a) + 127) // 255)
        r, g, b = bl(r), bl(g), bl(b)
        return ((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3).astype(np.uint16)
    return ((a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4).astype(np.uint16)


def bands_of(order, k=16):
    """the result rows in their order -> bands of k: (y0, y1)"""
    out = []
    for i in range(0, len(order), k):
        part = order[i:i + k]
        out.append((min(part), max(part) + 1))
    return out


# ---------------------------------------------------------------- BMP
def bmp(w, h, bpp, px, pal=None, topdown=False, comp=0, hdr=40, masks=None, ncolors=0):
    """px: h rows of w values (an index, or an int RGB / RGBA by the masks); the rows top first"""
    stride = (w * bpp + 31) // 32 * 4
    data = b''
    order = range(h) if topdown else range(h - 1, -1, -1)
    for y in order:
        row = bytearray(stride)
        for x in range(w):
            v = px[y][x]
            if bpp < 8:
                row[x * bpp // 8] |= v << (8 - bpp - (x * bpp) % 8)
            elif bpp == 8:
                row[x] = v
            elif bpp == 16:
                row[2 * x:2 * x + 2] = struct.pack('<H', v)
            elif bpp == 24:
                row[3 * x:3 * x + 3] = bytes((v & 255, v >> 8 & 255, v >> 16 & 255))
            else:
                row[4 * x:4 * x + 4] = struct.pack('<I', v)
        data += bytes(row)
    palb = b''.join(bytes((c[2], c[1], c[0], 0)) for c in (pal or []))
    extra = b''
    hd = struct.pack('<IiiHHIIiiII', hdr, w, -h if topdown else h, 1, bpp, comp, len(data), 2835, 2835, ncolors, 0)
    if hdr >= 52:
        m = (masks or (0, 0, 0, 0)) + (0,) * 4
        hd += struct.pack('<IIII', *m[:4])[:hdr - 40]
        hd += bytes(hdr - len(hd))
    elif masks and comp == 3:
        extra = struct.pack('<III', *masks[:3])
    off = 14 + len(hd) + len(extra) + len(palb)
    return b'BM' + struct.pack('<IHHI', off + len(data), 0, 0, off) + hd + extra + palb + data


def rng(seed):
    return random.Random(seed)


def bmp_cases():
    C = []
    r = rng(1)
    w, h = 37, 23
    pal2 = [(10, 200, 30), (250, 5, 128)]
    px = [[r.randrange(2) for _ in range(w)] for _ in range(h)]
    C.append(('b1', bmp(w, h, 1, px, pal2), np.array([[pal2[v] + (255,) for v in row] for row in px], np.uint8)))
    pal16 = [(r.randrange(256), r.randrange(256), r.randrange(256)) for _ in range(16)]
    px = [[r.randrange(16) for _ in range(w)] for _ in range(h)]
    C.append(('b4', bmp(w, h, 4, px, pal16, topdown=True), np.array([[pal16[v] + (255,) for v in row] for row in px], np.uint8)))
    pal = [(r.randrange(256), r.randrange(256), r.randrange(256)) for _ in range(100)]
    px = [[r.randrange(100) for _ in range(w)] for _ in range(h)]
    C.append(('b8', bmp(w, h, 8, px, pal, ncolors=100), np.array([[pal[v] + (255,) for v in row] for row in px], np.uint8)))

    def x5(v):
        return v << 3 | v >> 2
    px = [[r.randrange(1 << 15) for _ in range(w)] for _ in range(h)]
    C.append(('b555', bmp(w, h, 16, px), np.array([[(x5(v >> 10 & 31), x5(v >> 5 & 31), x5(v & 31), 255) for v in row] for row in px], np.uint8)))
    px = [[r.randrange(1 << 16) for _ in range(w)] for _ in range(h)]
    C.append(('b565', bmp(w, h, 16, px, comp=3, masks=(0xF800, 0x07E0, 0x1F)),
              np.array([[(x5(v >> 11), (v >> 5 & 63) << 2 | (v >> 5 & 63) >> 4, x5(v & 31), 255) for v in row] for row in px], np.uint8)))
    px = [[r.randrange(1 << 24) for _ in range(w)] for _ in range(h)]
    C.append(('b24', bmp(w, h, 24, px), np.array([[(v >> 16, v >> 8 & 255, v & 255, 255) for v in row] for row in px], np.uint8)))
    C.append(('b24t', bmp(w, h, 24, px, topdown=True), C[-1][2]))
    px = [[r.randrange(1 << 32) for _ in range(w)] for _ in range(h)]
    C.append(('b32', bmp(w, h, 32, px, hdr=108), np.array([[(v >> 16 & 255, v >> 8 & 255, v & 255, 255) for v in row] for row in px], np.uint8)))
    C.append(('b32a', bmp(w, h, 32, px, comp=3, hdr=124, masks=(0xFF0000, 0xFF00, 0xFF, 0xFF000000)),
              np.array([[(v >> 16 & 255, v >> 8 & 255, v & 255, v >> 24) for v in row] for row in px], np.uint8)))
    return C


# ---------------------------------------------------------------- PNG
def chunk(t, d):
    return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else b if pb <= pc else c


def filt(raw, prev, bpp, f):
    out = bytearray(len(raw))
    for i in range(len(raw)):
        a = raw[i - bpp] if i >= bpp else 0
        b = prev[i]
        c = prev[i - bpp] if i >= bpp else 0
        pr = (0, a, b, (a + b) >> 1, paeth(a, b, c))[f]
        out[i] = (raw[i] - pr) & 255
    return bytes(out)


def png(w, h, ct, d, samples, pal=None, trns=None, how='dynamic', split=0, interlace=0, filters=None):
    """samples: h rows of w tuples (channels) of ints at depth d"""
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]
    rowb = (w * ch * d + 7) // 8
    bpp = max(1, ch * d // 8)
    prev = bytes(rowb)
    data = b''
    for y in range(h):
        bits = 0
        nb = 0
        raw = bytearray()
        for x in range(w):
            for v in samples[y][x]:
                if d == 16:
                    raw += struct.pack('>H', v)
                elif d == 8:
                    raw.append(v)
                else:
                    bits = bits << d | v
                    nb += d
                    if nb == 8:
                        raw.append(bits)
                        bits = nb = 0
        if nb:
            raw.append(bits << (8 - nb))
        f = (filters or [0, 1, 2, 3, 4])[y % len(filters or [0, 1, 2, 3, 4])]
        data += bytes((f,)) + filt(bytes(raw), prev, bpp, f)
        prev = bytes(raw)
    if how == 'stored':
        z = zlib.compress(data, 0)
    elif how == 'fixed':
        o = zlib.compressobj(9, zlib.DEFLATED, 15, 9, zlib.Z_FIXED)
        z = o.compress(data) + o.flush()
    else:
        z = zlib.compress(data, 9)
    out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, d, ct, 0, 0, interlace))
    out += chunk(b'tEXt', b'Comment\0o7img')
    if pal:
        out += chunk(b'PLTE', b''.join(bytes(c) for c in pal))
    if trns is not None:
        out += chunk(b'tRNS', trns)
    if split:
        out += b''.join(chunk(b'IDAT', z[i:i + split]) for i in range(0, len(z), split))
    else:
        out += chunk(b'IDAT', z)
    return out + chunk(b'IEND', b'')


def png_cases():
    C = []
    r = rng(2)
    w, h = 29, 21
    for d in (1, 2, 4, 8, 16):
        m = (1 << d) - 1
        s = [[(r.randrange(m + 1),) for _ in range(w)] for _ in range(h)]
        sc = 255 // m if d < 8 else 1
        if d == 16:
            exp = [[(v[0] >> 8,) * 3 + (255,) for v in row] for row in s]
        else:
            exp = [[(v[0] * sc,) * 3 + (255,) for v in row] for row in s]
        C.append(('g%d' % d, png(w, h, 0, d, s, split=50 if d == 8 else 0), np.array(exp, np.uint8)))
    for d in (8, 16):                   # grey with a key
        key = 77 if d == 8 else 0x1234
        s = [[(key if r.randrange(4) == 0 else r.randrange(1 << d),) for _ in range(w)] for _ in range(h)]
        exp = [[((v[0] >> (d - 8)),) * 3 + (0 if v[0] == key else 255,) for v in row] for row in s]
        C.append(('gk%d' % d, png(w, h, 0, d, s, trns=struct.pack('>H', key)), np.array(exp, np.uint8)))
    for d in (8, 16):
        s = [[tuple(r.randrange(1 << d) for _ in range(3)) for _ in range(w)] for _ in range(h)]
        C.append(('rgb%d' % d, png(w, h, 2, d, s, how='fixed' if d == 8 else 'dynamic'),
                  np.array([[tuple(c >> (d - 8) for c in v) + (255,) for v in row] for row in s], np.uint8)))
    s = [[((x // 7) * 9 & 255, y * 11, 200) for x in range(29)] for y in range(21)]   # fixed codes with long matches (codes 280-287)
    C.append(('rgbfix', png(29, 21, 2, 8, s, how='fixed', filters=[0]), np.array([[v + (255,) for v in row] for row in s], np.uint8)))
    key = (10, 20, 30)
    s = [[key if r.randrange(3) == 0 else tuple(r.randrange(256) for _ in range(3)) for _ in range(w)] for _ in range(h)]
    C.append(('rgbk', png(w, h, 2, 8, s, trns=struct.pack('>HHH', *key), how='stored'),
              np.array([[v + (0 if v == key else 255,) for v in row] for row in s], np.uint8)))
    for d in (1, 2, 4, 8):
        n = 1 << d if d < 8 else 200
        pal = [(r.randrange(256), r.randrange(256), r.randrange(256)) for _ in range(n)]
        al = bytes(r.randrange(256) for _ in range(n // 2)) if d != 2 else None
        s = [[(r.randrange(n),) for _ in range(w)] for _ in range(h)]
        def a_of(i):
            return al[i] if al is not None and i < len(al) else 255
        C.append(('p%d' % d, png(w, h, 3, d, s, pal=pal, trns=al),
                  np.array([[pal[v[0]] + (a_of(v[0]),) for v in row] for row in s], np.uint8)))
    for d in (8, 16):
        s = [[(r.randrange(1 << d), r.randrange(1 << d)) for _ in range(w)] for _ in range(h)]
        C.append(('ga%d' % d, png(w, h, 4, d, s), np.array([[(v[0] >> (d - 8),) * 3 + (v[1] >> (d - 8),) for v in row] for row in s], np.uint8)))
        s = [[tuple(r.randrange(1 << d) for _ in range(4)) for _ in range(w)] for _ in range(h)]
        C.append(('rgba%d' % d, png(w, h, 6, d, s, split=7 if d == 16 else 0),
                  np.array([[tuple(c >> (d - 8) for c in v) for v in row] for row in s], np.uint8)))
    # a bigger one for the reduction: a smooth picture with alpha
    W, H = 300, 200
    s = [[((x * 255) // W, (y * 255) // H, ((x + y) * 7) & 255, (x * y) & 255) for x in range(W)] for y in range(H)]
    C.append(('big', png(W, H, 6, 8, s, filters=[4]), np.array(s, np.uint8)))
    C.append(('bigst', png(W, H, 6, 8, s, how='stored', filters=[0, 2]), np.array(s, np.uint8)))   # 240 KB: 4 stored blocks
    W = 2100                            # wider than a surface
    s = [[((x * 3) & 255, x >> 3 & 255, y * 40, 0) for x in range(W)] for y in range(6)]
    C.append(('wide', png(W, 6, 2, 8, [[p[:3] for p in row] for row in s], filters=[1]),
              np.array([[p[:3] + (255,) for p in row] for row in s], np.uint8)))
    return C


# ---------------------------------------------------------------- JPEG
def jpeg_cases(d):
    from PIL import Image
    r = rng(3)
    C = []
    W, H = 160, 96
    im = Image.new('RGB', (W, H))
    px = im.load()
    for y in range(H):
        for x in range(W):
            px[x, y] = ((x * 255) // W, (y * 255) // H, (x * y + r.randrange(40)) & 255)
    for name, sub in (('j444', 0), ('j422', 1), ('j420', 2)):
        im.save(os.path.join(d, name + '.jpg'), quality=90, subsampling=sub)
        C.append(name)
    im.convert('L').save(os.path.join(d, 'jgray.jpg'), quality=90)
    C.append('jgray')
    im.crop((0, 0, 37, 23)).save(os.path.join(d, 'jodd.jpg'), quality=85, subsampling=2)
    C.append('jodd')
    im.save(os.path.join(d, 'jprog.jpg'), quality=85, progressive=True)
    st = Image.new('RGB', (48, 32))     # rows of one colour: the IDCT's rows without AC (TJpgDec's shortcut, karabas)
    sp = st.load()
    for y in range(32):
        for x in range(48):
            sp[x, y] = ((y * 37) & 255, (y * 91 + 40) & 255, 255 - y * 7)
    st.save(os.path.join(d, 'jrows.jpg'), quality=95, subsampling=2)
    C.append('jrows')
    return C


def mcu_h(path):
    b = open(path, 'rb').read()
    i = 2
    while i < len(b):
        if b[i] != 0xFF:
            return 8
        m = b[i + 1]
        ln = b[i + 2] << 8 | b[i + 3]
        if m == 0xC0:
            nc = b[i + 9]
            vmax = max(b[i + 11 + 3 * k] & 15 for k in range(nc))
            return 8 * vmax
        i += 2 + ln
    return 8


# ---------------------------------------------------------------- the cases
def all_cases(d, cost):
    """(name, file, format, max_w, max_h, stop, ex, expect): expect = ('img', rgba) / ('jpeg', path) / ('err', e)"""
    files = {}
    srcs = {}
    for name, data, exp in bmp_cases() + png_cases():
        files[name + ('.bmp' if data[:2] == b'BM' else '.png')] = data
        srcs[name] = exp
    L = []

    def add(name, file, fmt=RGB565, mw=0, mh=0, stop=0, ex=1, expect=None):
        L.append((name, file, fmt, mw, mh, stop, ex, expect))
    for name in srcs:
        f = name + ('.bmp' if name.startswith('b') and not name.startswith('big') else '.png')
        if name in ('big', 'bigst', 'wide'):
            continue
        add(name, f, expect=('img', srcs[name]))
        add(name + '_4', f, fmt=ARGB4444, expect=('img', srcs[name]))
    add('bigfit', 'big.png', mw=64, mh=64, expect=('img', srcs['big']))
    add('bigfit4', 'big.png', fmt=ARGB4444, mw=100, mh=30, expect=('img', srcs['big']))
    add('bigsame', 'big.png', ex=0, expect=('img', srcs['big']))
    add('bigst', 'bigst.png', expect=('img', srcs['bigst']))
    add('b24fit', 'b24.bmp', mw=10, mh=10, expect=('img', srcs['b24']))
    add('wide', 'wide.png', expect=('img', srcs['wide']))
    add('stop2', 'big.png', stop=2, expect=('err', EINTR))
    add('stopb', 'b24.bmp', stop=1, expect=('err', EINTR))
    for j in jpeg_cases(d):
        add(j, j + '.jpg', expect=('jpeg', os.path.join(d, j + '.jpg')))
    add('j444_4', 'j444.jpg', fmt=ARGB4444, expect=('jpeg', os.path.join(d, 'j444.jpg')))
    add('jfit8', 'j420.jpg', mw=20, mh=12, expect=('jpeg', os.path.join(d, 'j420.jpg')))
    add('jfit', 'j420.jpg', mw=100, mh=100, expect=('jpeg', os.path.join(d, 'j420.jpg')))
    add('jstop', 'j420.jpg', stop=3, expect=('err', EINTR))
    # refused
    files['interl.png'] = png(8, 8, 0, 8, [[(x * y,) for x in range(8)] for y in range(8)], interlace=1)
    files['rle.bmp'] = bmp(4, 4, 8, [[0] * 4] * 4, [(0, 0, 0)], comp=1)
    files['os2.bmp'] = b'BM' + struct.pack('<IHHI', 26 + 6, 0, 0, 26) + struct.pack('<IHHHH', 12, 1, 1, 1, 24) + bytes(4)
    files['mask.bmp'] = bmp(2, 2, 16, [[0, 0], [0, 0]], comp=3, masks=(0x7C00, 0x03E0, 0x3E))
    files['short.png'] = files['g8.png'][:300]
    files['notimg.png'] = b'hello, this is not a picture at all ' * 4
    files['badz.png'] = files['rgb8.png'].replace(b'IDAT\x78', b'IDAT\x79', 1)
    files['nopal.png'] = png(4, 4, 3, 8, [[(0,)] * 4] * 4, pal=None)
    files['big.bmp'] = bmp(9000, 1, 24, [[0] * 9000])
    for n, e in (('interl.png', ENOSYS), ('rle.bmp', ENOSYS), ('os2.bmp', ENOSYS), ('mask.bmp', ENOSYS), ('jprog.jpg', ENOSYS),
                 ('short.png', EINVAL), ('notimg.png', EINVAL), ('badz.png', EINVAL), ('nopal.png', EINVAL), ('big.bmp', ENOSYS),
                 ('none.png', ENOENT)):
        add('e_' + n.replace('.', '_'), n, expect=('err', e))
    add('e_fmt', 'g8.png', fmt=CLUT8, expect=('err', EINVAL))
    if cost:
        add('costjpg', 'cost.jpg', expect=('jpeg', os.path.join(d, 'cost.jpg')))
        add('costshot', 'shot.png', expect=('cost', None))
        add('costphoto', 'photo.png', expect=('cost', None))
        add('costbmp', 'photo.bmp', expect=('cost', None))
    infos = [('ib24', 'b24.bmp', (0, 1, 37, 23, 24, 0)), ('ib32a', 'b32a.bmp', (0, 1, 37, 23, 32, 1)),
             ('ip4', 'p4.png', (0, 2, 29, 21, 4, 1)), ('irgb16', 'rgb16.png', (0, 2, 29, 21, 48, 0)),
             ('iga8', 'ga8.png', (0, 2, 29, 21, 16, 1)), ('ij420', 'j420.jpg', (0, 3, 160, 96, 24, 0)),
             ('ijgray', 'jgray.jpg', (0, 3, 160, 96, 8, 0)), ('iprog', 'jprog.jpg', (ENOSYS, 3, 160, 96, 24, 0)),
             ('iinter', 'interl.png', (ENOSYS, 2, 8, 8, 8, 0)), ('inot', 'notimg.png', (EINVAL, 0, 0, 0, 0, 0)),
             ('inone', 'none.png', (ENOENT, 0, 0, 0, 0, 0))]
    return files, L, infos


def cost_files(d):
    from PIL import Image, ImageDraw, ImageFilter
    here = os.path.dirname(os.path.abspath(__file__))
    shot = Image.open(os.path.join(here, '../../../docs/sketches/o7-media.png')).convert('RGB').crop((0, 40, 1024, 680))
    shot.save(os.path.join(d, 'shot.png'))
    r = rng(5)
    im = Image.new('RGB', (1024, 640))
    dr = ImageDraw.Draw(im)
    for y in range(640):
        dr.line([(0, y), (1024, y)], fill=(40 + y * 150 // 640, 50 + y * 60 // 640, 120 - y * 60 // 640))
    for _ in range(60):
        x, y, rr = r.randrange(1024), r.randrange(640), r.randrange(10, 120)
        dr.ellipse([x - rr, y - rr, x + rr, y + rr], fill=(r.randrange(256), r.randrange(256), r.randrange(256)))
    im = im.filter(ImageFilter.GaussianBlur(3))
    a = np.array(im).astype(np.int32)
    a += np.array([[r.randrange(-6, 7) for _ in range(1024)] for _ in range(640)])[:, :, None]
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    im.save(os.path.join(d, 'cost.jpg'), quality=85, subsampling=2)
    im.save(os.path.join(d, 'photo.png'))
    im.save(os.path.join(d, 'photo.bmp'))


def make(d, cost):
    files, L, infos = all_cases(d, cost)
    for n, b in files.items():
        open(os.path.join(d, n), 'wb').write(b)
    if cost:
        cost_files(d)
    with open(os.path.join(d, 'cases.txt'), 'w') as f:
        for name, file, fmt, mw, mh, stop, ex, _ in L:
            f.write('L %s %s %d %d %d %d %d\n' % (name, file, fmt, mw, mh, stop, ex))
        for name, file, _ in infos:
            f.write('I %s %s\n' % (name, file))


def tj(tjref, path, sc):
    o = subprocess.run([tjref, path, str(sc)], capture_output=True, check=True).stdout
    nl = o.index(b'\n')
    w, h = map(int, o[:nl].split())
    a = np.frombuffer(o[nl + 1:], np.uint8).reshape(h, w, 3)
    return np.concatenate([a, np.full((h, w, 1), 255, np.uint8)], axis=2)


def check(d, out, log, tjref):
    files, L, infos = all_cases(d, os.path.exists(os.path.join(d, 'cost.jpg')))
    got = {}
    for line in open(log, errors='replace'):
        p = line.split()
        if line.startswith('CASE '):
            bands = [tuple(map(int, b.split('-'))) for b in line.split('bands:')[1].split()]
            got[p[1]] = (int(p[2]), int(p[3]), int(p[4]), bands)
        elif line.startswith('INFO '):
            got[p[1]] = tuple(int(x) for x in p[2:8])
    errs, n_img = [], 0
    for name, file, fmt, mw, mh, stop, ex, (kind, val) in L:
        if name not in got:
            errs.append('%s: no CASE line' % name)
            continue
        e, w, h, bands = got[name]
        if kind == 'err':
            if e != val:
                errs.append('%s: error %d, want %d' % (name, e, val))
            elif stop and len(bands) != stop:
                errs.append('%s: %d bands before the stop, want %d' % (name, len(bands), stop))
            continue
        if e:
            errs.append('%s: error %d' % (name, e))
            continue
        if kind == 'cost':
            continue
        mcu = 16
        if kind == 'jpeg':
            iw, ih = struct.unpack('>HH', _sof(val))
            ow, oh = fit(iw, ih, mw if ex else 0, mh if ex else 0)
            sc = 3 if iw >= 8 * ow and ih >= 8 * oh else 0
            src = tj(tjref, val, sc)
            mcu = mcu_h(val) >> sc
            order = None
        else:
            src = val
            ow, oh = fit(src.shape[1], src.shape[0], mw if ex else 0, mh if ex else 0)
            order = list(range(src.shape[0]))
            if file.endswith('.bmp') and files[file][22:26] != b'' and struct.unpack('<i', files[file][22:26])[0] > 0:
                order = order[::-1]     # bottom-up
        if (w, h) != (ow, oh):
            errs.append('%s: %d x %d, want %d x %d' % (name, w, h, ow, oh))
            continue
        want = model(src, ow, oh, fmt)
        raw = open(os.path.join(out, name + '.raw'), 'rb').read()
        rw, rh = struct.unpack('>II', raw[:8])
        img = np.frombuffer(raw[8:], '>u2').reshape(rh, rw)
        if not np.array_equal(img, want):
            ys, xs = np.nonzero(img != want)
            errs.append('%s: %d points differ, first (%d, %d): %04X, want %04X' % (name, len(ys), xs[0], ys[0], img[ys[0], xs[0]], want[ys[0], xs[0]]))
            continue
        sh = src.shape[0]
        if not ex:
            wb = []
        elif kind == 'jpeg' and (ow, oh) == (src.shape[1], sh):
            wb = [(y, min(y + mcu, oh)) for y in range(0, oh, mcu)]
        else:
            o = order if order is not None else list(range(sh))
            wb = bands_of(rows_order(sh, oh, o) if (ow, oh) != (src.shape[1], sh) else o)
        if bands != wb:
            errs.append('%s: bands %s, want %s' % (name, bands[:6], wb[:6]))
            continue
        n_img += 1
    for name, file, want in infos:
        if got.get(name) != want:
            errs.append('%s: info %s, want %s' % (name, got.get(name), want))
    se, n_save = saves(out)
    errs += se
    for e in errs:
        print('imgcheck: ' + e)
    if errs:
        sys.exit(1)
    print('imgcheck: %d pictures point by point (BMP, PNG, JPEG; RGB565 / ARGB4444; reduced; bands), %d refusals, %d infos'
          % (n_img, sum(1 for c in L if c[7][0] == 'err'), len(infos)))
    print('imgcheck: %d PNG files of mv_image_save read by PIL as their surfaces' % n_save)


def deflate(prog):
    """Б1.4: os/gfx/deflate.c built on the PC (dflhost.c): what it gives, zlib inflates back to the input; the sizes
    (a run of one byte, the rows of a picture: small)"""
    import random
    import subprocess
    import zlib
    rnd = random.Random(14)
    noise = bytes(rnd.getrandbits(8) for _ in range(90000))
    text = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'os', 'gfx', 'image.c'), 'rb').read()
    row = bytes([0]) + bytes((x * 7) & 255 for x in range(1920))
    cases = [('empty', b'', 7, 0, 0, None), ('one byte', b'a', 1, 0, 0, None), ('abc x 4', b'abc' * 4, 1, 0, 0, None),
             ('noise', noise, 4096, 0, 0, None), ('zeros 300 KB', bytes(300000), 1000, 0, 0, 3000),
             ('rows of a picture', row * 100, 1921, 3, 1921, 2500), ('text x 4', text * 4, 333, 0, 0, None),
             ('mixed, pieces of 65535', (text[:40000] + noise[:70000] + bytes(90000)) * 2, 65535, 0, 0, None),
             ('a row 40000 back (> 32 KB)', noise[:40000] * 3, 50000, 3, 40000, None),
             ('one byte pieces', text[:20000], 1, 3, 600, None),
             ('a row 32769 back (one too far)', (noise + noise)[:32769] * 2, 7000, 0, 32769, None),
             ('rows 20000 long: 32 KB history kept', noise[:20000] * 10, 4096, 0, 20000, 25000),
             ('9000 bytes x 30 by the hash alone', noise[:9000] * 30, 4096, 0, 0, 24000)]
    errs = []
    for name, data, chunk, d1, d2, most in cases:
        o = subprocess.run([prog, str(chunk), str(d1), str(d2)], input=data, capture_output=True)
        try:
            back = zlib.decompress(o.stdout)
        except zlib.error as e:
            back = 'zlib: %s' % e
        if o.returncode or back != data:
            errs.append('deflate %s: not inflated back (%s)' % (name, back if isinstance(back, str) else '%d bytes' % len(back)))
        elif most and len(o.stdout) > most:
            errs.append('deflate %s: %d bytes, %d at most' % (name, len(o.stdout), most))
    return errs, len(cases)


def saves(out):
    """Б1.4: mv_image_save's files, read by PIL (its own inflate, CRCs checked), against the surfaces' pixels"""
    from PIL import Image
    errs, n = [], 0
    for name, alpha in (('s1', 0), ('s2', 1), ('s3', 0), ('s4', 0), ('s5', 0)):
        raw = open(os.path.join(out, name + '.raw'), 'rb').read()
        rw, rh = struct.unpack('>II', raw[:8])
        px = np.frombuffer(raw[8:], '>u2').reshape(rh, rw).astype(np.uint32)
        if alpha:
            want = np.stack([(px >> 8 & 15) * 17, (px >> 4 & 15) * 17, (px & 15) * 17, (px >> 12) * 17], -1)
        else:
            r, g, b = px >> 11, px >> 5 & 63, px & 31
            want = np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], -1)
        try:
            im = Image.open(os.path.join(out, name + '.png'))
            im.load()
            mode = im.mode
            got = np.asarray(im).astype(np.uint32)
        except Exception as e:      # noqa: BLE001
            errs.append('%s.png: PIL: %s' % (name, e))
            continue
        if mode != ('RGBA' if alpha else 'RGB') or got.shape != want.shape or not np.array_equal(got, want):
            errs.append('%s.png: %s %s, not as its surface' % (name, mode, got.shape))
            continue
        n += 1
    return errs, n


def _sof(path):
    b = open(path, 'rb').read()
    i = 2
    while i < len(b):
        m = b[i + 1]
        ln = b[i + 2] << 8 | b[i + 3]
        if m in (0xC0, 0xC2):
            return bytes((b[i + 7], b[i + 8], b[i + 5], b[i + 6]))      # w, h big-endian
        i += 2 + ln
    raise ValueError(path)


if __name__ == '__main__':
    if sys.argv[1] == 'deflate':
        e, n = deflate(sys.argv[2])
        for x in e:
            print('imgcheck: ' + x)
        if e:
            sys.exit(1)
        print('imgcheck: deflate on the PC: %d inputs inflated back by zlib' % n)
    elif sys.argv[1] == 'make':
        make(sys.argv[2], '--cost' in sys.argv)
    else:
        check(*sys.argv[2:6])
