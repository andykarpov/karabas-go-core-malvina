#!/usr/bin/env python3
"""О7.4: ProTracker modules made here (the tests' and the demo image's; no third-party songs): samples by formulas
(a square, a saw, a sine with a loop, a noise burst, a short kick), patterns from a seeded generator with most of
the effects micromod plays: arpeggio, portamento up / down, tone portamento, vibrato, tremolo, the panning (8xx:
both sides mixed), sample offset, volume slides, set volume, pattern break, position jump, the speed and the tempo,
the E effects (fine slides, retrigger, note cut / delay, pattern loop).

    mkmod.py <out.mod> <channels 4 | 8> <seed> [patterns [rows]]   (rows < 64: a pattern break after them: short songs)"""
import math
import random
import struct
import sys

PERIODS = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
           428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
           214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]


def samples():
    """(name, bytes signed 8, volume, finetune, loop start, loop length) - lengths even"""
    out = []
    sq = bytes(((40 if (i // 16) % 2 else -40) & 255) for i in range(64))
    out.append(('square', sq, 48, 0, 0, 64))
    saw = bytes(((i * 4 - 128) & 255) for i in range(64))
    out.append(('saw', saw, 40, 3, 0, 64))
    sine = bytes((int(round(100 * math.sin(2 * math.pi * i / 128))) & 255) for i in range(1024))
    out.append(('sine', sine, 64, -2 & 15, 512, 512))
    r = random.Random(7)
    nz = bytes((int(r.uniform(-90, 90) * (1 - i / 3000)) & 255) for i in range(3000))
    out.append(('noise', nz, 36, 0, 0, 0))   # one shot
    kick = bytes((int(110 * math.sin(i * (0.25 - i / 9000)) * (1 - i / 1800)) & 255) for i in range(1800))
    out.append(('kick', kick, 64, 0, 0, 0))
    return out


def effect(r, ch, row):
    """a random effect (often none): (command, parameter)"""
    k = r.random()
    if k < 0.45:
        return 0, 0
    c = r.choice([0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7, 0x8, 0x9, 0xA, 0xC, 0xE, 0xE, 0xF])
    if c == 0x0:
        return 0, r.choice([0x37, 0x47, 0x0C])
    if c in (1, 2):
        return c, r.randrange(1, 12)
    if c == 3:
        return 3, r.randrange(4, 40)
    if c in (4, 7):
        return c, r.randrange(1, 16) << 4 | r.randrange(1, 16)
    if c in (5, 6):
        return c, r.choice([0x10, 0x01, 0x20, 0x02])
    if c == 8:
        return 8, r.choice([0x00, 0x40, 0x80, 0xC0, 0xFF])
    if c == 9:
        return 9, r.randrange(1, 8)
    if c == 0xA:
        return 0xA, r.choice([0x10, 0x01, 0x40, 0x04, 0x02])
    if c == 0xC:
        return 0xC, r.randrange(0, 65)
    if c == 0xE:
        x = r.choice([0x1, 0x2, 0x9, 0xA, 0xB, 0xC, 0xD])
        return 0xE, x << 4 | r.randrange(1, 6)
    return 0xF, r.choice([3, 4, 5, 6, 125, 140, 100])


def pattern(r, nch, p, npat, nrows=64):
    rows = []
    for row in range(64):
        cells = []
        for ch in range(nch):
            per = ins = 0
            if r.random() < (0.5 if ch % 4 == 0 else 0.3):
                ins = r.randrange(1, 6)
                per = PERIODS[r.randrange(6, 30) if ins < 4 else r.randrange(0, 12)]
            c, v = effect(r, ch, row)
            cells.append((per, ins, c, v))
        rows.append(cells)
    if p == 1:
        rows[40][1] = rows[40][1][:2] + (0xD, 0x08)     # a break to row 8 of the next
    if p == npat - 1:
        rows[63][0] = rows[63][0][:2] + (0xB, 0x01)     # the song loops to position 1 (its end: the duration)
    if p == 2:
        rows[10][2] = rows[10][2][:2] + (0xE, 0x60)     # a pattern loop: set at 10, 2 times at 20
        rows[20][2] = rows[20][2][:2] + (0xE, 0x62)
    if nrows < 64:
        for row in range(nrows):                        # the tempo kept: no speed / tempo / jumps / loops in them
            rows[row] = [c[:2] + ((0, 0) if c[2] in (0xB, 0xD, 0xF) or (c[2] == 0xE and c[3] >> 4 in (6, 0xE)) else c[2:]) for c in rows[row]]
        rows[nrows - 1][0] = rows[nrows - 1][0][:2] + (0xD, 0x00)
    return rows


def make(nch, seed, npat=4, nrows=64):
    r = random.Random(seed)
    sm = samples()
    hdr = b'malvina test %d' % seed
    hdr = hdr.ljust(20, b'\0')
    for k in range(31):
        if k < len(sm):
            name, data, vol, ft, ls, ll = sm[k]
            hdr += name.encode().ljust(22, b'\0')
            hdr += struct.pack('>HBBHH', len(data) // 2, ft, vol, ls // 2, max(ll // 2, 1))
        else:
            hdr += b'\0' * 22 + struct.pack('>HBBHH', 0, 0, 0, 0, 1)
    order = [0, 1, 2, 3, 1, 2][:max(npat + 2, 1)]
    order = [o % npat for o in order]
    hdr += bytes([len(order), 127]) + bytes(order + [0] * (128 - len(order)))
    hdr += b'M.K.' if nch == 4 else b'%dCHN' % nch
    body = b''
    for p in range(npat):
        for cells in pattern(r, nch, p, npat, nrows):
            for per, ins, c, v in cells:
                body += bytes([(ins & 0xF0) | per >> 8, per & 255, (ins & 15) << 4 | c, v])
    for s in sm:
        body += s[1]
    return hdr + body


def main():
    out, nch, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    npat = int(sys.argv[4]) if len(sys.argv) > 4 else 4
    nrows = int(sys.argv[5]) if len(sys.argv) > 5 else 64
    open(out, 'wb').write(make(nch, seed, npat, nrows))


if __name__ == '__main__':
    main()
