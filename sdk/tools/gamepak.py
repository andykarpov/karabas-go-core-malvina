#!/usr/bin/env python3
"""О51: a game's pictures packed (/disk/System/Games/chess.pak ...), read by apps/games/gamepak.c.

  gamepak.py <file> <out.pak>      packs a file (chess.set, cards.deck ...: tools/mkchessset.py ...), whatever is in it
  gamepak.py --check <file> <pak>  unpacks, compares

Blocks of 32 KB, each packed alone, so a place in the file is reached without what is before it. Big-endian:
    "MVPACK1\0", u32 the file's size, u32 32768, u32 the longest packed block, u32 the blocks (n), n + 1 x u32 their
    places in the pak (the last: the pak's end); then the blocks: MVP1 streams (tools/mvp.py: LZ over 16-bit words, the 68000
    unpacks them faster than the card gives the bytes), w = the block's words, h = 1. An odd file gets a zero byte in its last block."""
import struct
import sys
import mvp

BLOCK, CHAIN = 32768, 256


def lz(a):
    """16-bit words -> the tokens of MVP1: the longest copy from anywhere before, a longer one a word later taken instead"""
    n, seen, out, lit = len(a), {}, [], []

    def add(p):
        if p + 2 < n:
            seen.setdefault((a[p], a[p + 1], a[p + 2]), []).append(p)

    def longest(i):
        best, d = 0, 0
        cand = seen.get((a[i], a[i + 1], a[i + 2]), ())[-CHAIN:] if i + 2 < n else ()
        for p in reversed(([i - 1] if i and a[i] == a[i - 1] else []) + list(cand)):
            k = 0
            while i + k < n and a[p + k] == a[i + k]:
                k += 1
            if k > best:
                best, d = k, i - p
        return best, d

    def flush():
        if lit:
            out.append(len(lit) - 1)
            out.extend(lit)
            lit.clear()
    i = 0
    while i < n:
        k, d = longest(i)
        if k >= (4 if lit else 3):
            add(i)
            if i + 1 < n and longest(i + 1)[0] > k + 1:
                lit.append(a[i])
                i += 1
                continue
            flush()
            k = min(k, mvp.MAXRUN)
            out += [0x8000 | (k - 2), d - 1]
            for p in range(i + 1, i + k):
                add(p)
            i += k
        else:
            lit.append(a[i])
            add(i)
            i += 1
    flush()
    return out


def pack(data):
    blocks = []
    for o in range(0, len(data), BLOCK):
        b = data[o:o + BLOCK]
        b += b'\0' * (len(b) & 1)
        s = lz(struct.unpack('>%dH' % (len(b) // 2), b))
        blocks.append(struct.pack('>4sHHII', b'MVP1', len(b) // 2, 1, 2 * len(s), mvp.checksum(s)) + struct.pack('>%dH' % len(s), *s))
    at = [24 + 4 * (len(blocks) + 1)]
    for b in blocks:
        at.append(at[-1] + len(b))
    return b'MVPACK1\0' + struct.pack('>4I', len(data), BLOCK, max(map(len, blocks)), len(blocks)) \
        + struct.pack('>%dI' % len(at), *at) + b''.join(blocks)


def unpack(pak):
    size, block, longest, n = struct.unpack('>4I', pak[8:24])
    at = struct.unpack('>%dI' % (n + 1), pak[24:28 + 4 * n])
    if pak[:8] != b'MVPACK1\0' or block != BLOCK or at[-1] != len(pak) or max(b - a for a, b in zip(at, at[1:])) != longest:
        raise ValueError('not a pak')
    return b''.join(mvp.unpack(pak[a:b]).astype('>u2').tobytes() for a, b in zip(at, at[1:]))[:size]


def main():
    if sys.argv[1] == '--check':
        if unpack(open(sys.argv[3], 'rb').read()) != open(sys.argv[2], 'rb').read():
            raise SystemExit('gamepak: %s differs' % sys.argv[3])
        return
    open(sys.argv[2], 'wb').write(pack(open(sys.argv[1], 'rb').read()))


if __name__ == '__main__':
    main()
