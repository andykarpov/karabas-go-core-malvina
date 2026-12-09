#!/usr/bin/env python3
"""MVP1: a packed RGB565 picture (О8: the boot screen, the wallpaper), made on the PC, unpacked by the boot ROM and
by wm (sdk/os/gfx/mvp.c). LZ over 16-bit words, made for the ordered dither of the blitter (its 4 x 4 pattern
repeats 4 pixels across and 4 rows down), so unpacking is almost only copying.

    header, 16 bytes, big-endian:  'MVP1', u16 w, u16 h, u32 n (the bytes of the stream), u32 sum (of the pixels)
    the stream, tokens:  0x00-0x7F  t + 1 words follow as they are (2 bytes each, big-endian)
                         0x80-0xFF  (t & 0x7F) + 2 words copied from d words back; d - 1 follows (u16), d <= done
    sum: s = rol(s, 1) + word over all w * h pixels in order (rows top down), from 0.

    python3 sdk/tools/mvp.py in.png out.mvp      a picture (RGB) -> MVP1 (its colours cut to RGB565: dither first)
    python3 sdk/tools/mvp.py --check f.mvp       unpacks, says the size and the packing"""
import struct
import sys
import numpy as np

MAXLIT, MAXRUN, MAXD = 128, 129, 65536


def checksum(words):
    s = 0
    for w in words:
        s = (((s << 1) | (s >> 31)) & 0xFFFFFFFF) + int(w) & 0xFFFFFFFF
    return s


def rgb565(rgb):
    """(h, w, 3) 8-bit -> (h, w) u16 RGB565 (cut, no rounding: the colours are already the dither's)"""
    rgb = np.asarray(rgb).astype(np.uint32)
    return ((rgb[..., 0] >> 3) << 11 | (rgb[..., 1] >> 2) << 5 | rgb[..., 2] >> 3).astype(np.uint16)


def offsets(w):
    o = {1, 2, 3, 4, 8, 12, 16}
    for k in range(1, MAXD // w + 1):
        for dx in (0, -4, 4, -8, 8):
            if 0 < k * w + dx <= MAXD:
                o.add(k * w + dx)
    return sorted(o)


def pack(px):
    """px: (h, w) u16 -> the file's bytes"""
    h, w = px.shape
    a = px.ravel().astype(np.int64)
    n = len(a)
    offs = offsets(w)
    best_len = np.zeros(n, np.int32)
    best_off = np.zeros(n, np.int32)
    for d in offs:                                       # the run of equal words at each position, per distance
        if d >= n:
            continue
        eq = np.zeros(n, bool)
        eq[d:] = a[d:] == a[:-d]
        stop = np.where(eq, n, np.arange(n))             # the first unequal position at or after each one
        r = (np.minimum.accumulate(stop[::-1])[::-1] - np.arange(n)).astype(np.int32)
        m = r > best_len
        best_len[m] = r[m]
        best_off[m] = d
    out = bytearray()
    lit = []

    def flush():
        while lit:
            k = lit[:MAXLIT]
            del lit[:MAXLIT]
            out.append(len(k) - 1)
            for v in k:
                out.extend(struct.pack('>H', v))
    i = 0
    while i < n:
        L = int(best_len[i])
        if L >= 2:
            flush()
            L = min(L, MAXRUN)
            out.append(0x80 | (L - 2))
            out += struct.pack('>H', int(best_off[i]) - 1)
            i += L
        else:
            lit.append(int(a[i]))
            i += 1
    flush()
    return struct.pack('>4sHHII', b'MVP1', w, h, len(out), checksum(a)) + bytes(out)


def unpack(data):
    """the file's bytes -> (h, w) u16, or ValueError: the same checks as mvp.c"""
    if len(data) < 16 or data[:4] != b'MVP1':
        raise ValueError('not MVP1')
    w, h, n, s = struct.unpack('>HHII', data[4:16])
    if len(data) != 16 + n:
        raise ValueError('size')
    st, o, out, total = data[16:], 0, [], w * h
    while o < n:
        t = st[o]
        o += 1
        if t < 0x80:
            k = t + 1
            if o + 2 * k > n or len(out) + k > total:
                raise ValueError('literal past the end')
            out += struct.unpack('>%dH' % k, st[o:o + 2 * k])
            o += 2 * k
        else:
            k = (t & 0x7F) + 2
            if o + 2 > n:
                raise ValueError('match past the end')
            d = struct.unpack('>H', st[o:o + 2])[0] + 1
            o += 2
            if d > len(out) or len(out) + k > total:
                raise ValueError('bad match')
            for _ in range(k):
                out.append(out[-d])
    if len(out) != total or checksum(out) != s:
        raise ValueError('short or sum')
    return np.array(out, np.uint16).reshape(h, w)


def main():
    from PIL import Image
    if sys.argv[1] == '--check':
        d = open(sys.argv[2], 'rb').read()
        px = unpack(d)
        print('%s: %d x %d, %d bytes (%.1f %% of %d)' % (sys.argv[2], px.shape[1], px.shape[0], len(d),
                                                       100.0 * len(d) / px.size / 2, px.size * 2))
        return
    px = rgb565(np.asarray(Image.open(sys.argv[1]).convert('RGB')))
    open(sys.argv[2], 'wb').write(pack(px))


if __name__ == '__main__':
    main()
