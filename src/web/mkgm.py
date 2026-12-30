#!/usr/bin/env python3
"""О73.4: the instruments of the page's MIDI synth, a file each: FluidR3 GM (Frank Wen, MIT) cut up.

mkgm.py <FluidR3_GM.sf2> <out dir>      -> <n>.sf3: n = 0..127 the GM programs, 128 + kit the drum kits
A stereo pair of samples becomes its left one in the middle, as loud as the pair (the room is made by the synth); long samples are
Ogg Vorbis (ffmpeg's libvorbis), short loops stay 16 bit; the modulators, which TinySoundFont does not read, are left out.
"""
import os, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

KITS = [0, 8, 16, 24, 25, 32, 40, 48]
RAW = 16384                             # samples: a shorter one is not compressed
PAN, KEYS, VELS, INST, ATT, COARSE, FINE, SAMPLE, MODES, ROOT = 17, 43, 44, 41, 48, 51, 52, 53, 54, 58
src, out = sys.argv[1:3]
os.makedirs(out, exist_ok=True)
b = open(src, "rb").read()
ck = {}


def walk(a, e):
    while a < e:
        i, n = b[a:a + 4], struct.unpack("<I", b[a + 4:a + 8])[0]
        if i in (b"LIST", b"RIFF"):
            walk(a + 12, a + 8 + n)
        else:
            ck[i] = (a + 8, n)
        a += 8 + n + (n & 1)


def recs(k, f):
    a, n = ck[k]
    return [list(x) for x in struct.iter_unpack(f, b[a:a + n])]


walk(0, len(b))
phdr, pbag, pgen = recs(b"phdr", "<20sHHHIII"), recs(b"pbag", "<HH"), recs(b"pgen", "<HH")
inst, ibag, igen, shdr = recs(b"inst", "<20sH"), recs(b"ibag", "<HH"), recs(b"igen", "<HH"), recs(b"shdr", "<20sIIIIIBbHH")
s16 = lambda v: v - 65536 if v > 32767 else v


def zones(bag, gen, a, e):
    return [[tuple(g) for g in gen[bag[z][0]:bag[z + 1][0]]] for z in range(a, e)]


def quieter(z, base, add):
    """the attenuation as FluidSynth (and the E-mu chips) take it, 0.4 of what is written; add: more of it, 0.1 dB"""
    g = dict(z)
    if ATT not in g and not add:
        return z
    v = max(0, round(s16(g.get(ATT, base)) * .4) + add)
    z = [x for x in z if x[0] != ATT]
    return z[:-1] + [(ATT, v), z[-1]] if z and z[-1][0] in (INST, SAMPLE) else z + [(ATT, v)]


def instrument(k):
    zs = zones(ibag, igen, inst[k][1], inst[k + 1][1])
    common = dict(zs[0]) if zs and SAMPLE not in dict(zs[0]) else {}
    ds = [{**common, **dict(z)} for z in zs]
    pan = [s16(d.get(PAN, 0)) for d in ds]

    def tune(d):
        s = shdr[d[SAMPLE]]
        return (d.get(ROOT, s[6]), s[5], s[7] + s16(d.get(FINE, 0)), d.get(COARSE, 0), d.get(KEYS), d.get(VELS), d.get(MODES, 0))
    gone, pair = set(), set()
    for i, d in enumerate(ds):
        if SAMPLE not in d or pan[i] > -450:
            continue
        for j, e in enumerate(ds):
            if SAMPLE in e and pan[j] >= 450 and j not in gone and e[SAMPLE] != d[SAMPLE] and tune(d) == tune(e):
                gone.add(j)
                pair.add(i)
                break
    r = []
    for i, z in enumerate(zs):
        if i in gone or (z and SAMPLE not in ds[i] and i):
            continue
        if i in pair:
            z = [(g, 0) if g == PAN else (g, v) for g, v in z]
            if PAN not in dict(z):
                z = z[:-1] + [(PAN, 0), z[-1]]
        r.append(quieter(z, common.get(ATT, 0), 0 if i in pair else 30) if SAMPLE in ds[i] else quieter(z, 0, 0))
    return r


def ogg(pcm, rate):
    r = subprocess.run(["ffmpeg", "-v", "error", "-f", "s16le", "-ar", str(rate), "-ac", "1", "-i", "-", "-c:a", "libvorbis", "-q:a", "4",
                        "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", "-serial_offset", "1", "-f", "ogg", "-"], input=pcm, stdout=subprocess.PIPE, check=True)
    return r.stdout


done = {}                               # (sample, its length) -> Ogg
def chunk(i, d):
    return i + struct.pack("<I", len(d)) + d + bytes(len(d) & 1)


def font(p):
    h = phdr[p]
    pz = zones(pbag, pgen, h[3], phdr[p + 1][3])
    ins = sorted({v for z in pz for g, v in z if g == INST})
    iz = {k: instrument(k) for k in ins}
    use, far = {}, {}                   # sample -> is it heard after its loop; where the farthest loop of a zone ends
    for k in ins:
        glob = dict(iz[k][0]) if SAMPLE not in dict(iz[k][0]) else {}
        for z in iz[k]:
            d = {**glob, **dict(z)}
            if SAMPLE in d:
                s = d[SAMPLE]
                use[s] = use.get(s, False) or d.get(MODES, 0) & 3 != 1
                if d.get(MODES, 0) & 1:  # a zone may move the loop, past the sample's end too
                    far[s] = max(far.get(s, 0), shdr[s][4] + s16(d.get(3, 0)) + 32768 * s16(d.get(50, 0)))
    size = {s: max(shdr[s][2] if tail else min(shdr[s][2], shdr[s][4] + 64), far.get(s, 0) + 2) - shdr[s][1] for s, tail in use.items()}
    order = sorted(use, key=lambda s: (size[s] >= RAW, s))
    data, heads, base = bytearray(), [], ck[b"smpl"][0]
    for s in order:
        x = shdr[s]
        pcm = b[base + 2 * x[1]:base + 2 * (x[1] + size[s])]
        ls, le = x[3] - x[1], x[4] - x[1]
        if size[s] < RAW:
            at = len(data) // 2
            data += pcm + bytes(16)
            heads.append([x[0], at, len(data) // 2, at + ls, at + le, x[5], x[6], x[7], 0, 1])
        else:
            k = (s, size[s])
            if k not in done:
                done[k] = ogg(pcm, x[5])
            at = len(data)
            data += done[k]
            heads.append([x[0], at, len(data), ls, le, x[5], x[6], x[7], 0, 0x11])
    data += bytes(len(data) & 1)        # TinySoundFont does not step over a pad byte
    heads.append([b"EOS", 0, 0, 0, 0, 0, 0, 0, 0, 0x10])
    new = {s: i for i, s in enumerate(order)}
    ih, ib, ig, pb, pg = [], [], [], [], []
    for k in ins:
        ih.append((inst[k][0], len(ib)))
        for z in iz[k]:
            ib.append((len(ig), 0))
            ig += [(g, new[v]) if g == SAMPLE else (g, v) for g, v in z]
    ih.append((b"EOI", len(ib)))
    ib.append((len(ig), 0))
    ig.append((0, 0))
    for z in pz:
        pb.append((len(pg), 0))
        pg += [(g, ins.index(v)) if g == INST else (g, v) for g, v in quieter(z, 0, 0)]
    pb.append((len(pg), 0))
    pg.append((0, 0))
    pk = lambda f, r: b"".join(struct.pack(f, *x) for x in r)
    ph = [(h[0], h[1], h[2], 0, 0, 0, 0), (b"EOP", 0, 0, len(pb) - 1, 0, 0, 0)]
    pd = chunk(b"phdr", pk("<20sHHHIII", ph)) + chunk(b"pbag", pk("<HH", pb)) + chunk(b"pmod", bytes(10)) + chunk(b"pgen", pk("<HH", pg)) \
        + chunk(b"inst", pk("<20sH", ih)) + chunk(b"ibag", pk("<HH", ib)) + chunk(b"imod", bytes(10)) + chunk(b"igen", pk("<HH", ig)) \
        + chunk(b"shdr", pk("<20sIIIIIBbHH", heads))
    info = chunk(b"ifil", struct.pack("<HH", 3, 1)) + chunk(b"INAM", b"Fluid R3 GM cut\0") + chunk(b"ICOP", b"Frank Wen 2000-2002, 2008; Toby Smithe 2008; MIT\0\0")
    body = b"sfbk" + chunk(b"LIST", b"INFO" + info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", bytes(data))) + chunk(b"LIST", b"pdta" + pd)
    n = h[1] + (128 if h[2] == 128 else 0)
    with open(f"{out}/{n}.sf3", "wb") as f:
        f.write(chunk(b"RIFF", body))
    return n, h[0].split(b"\0")[0].decode(), len(body), sum(size[s] for s in order)


want = [i for i, h in enumerate(phdr[:-1]) if h[2] == 0 or h[2] == 128 and h[1] in KITS]
with ThreadPoolExecutor(3) as ex:
    r = sorted(ex.map(font, want))
assert [x[0] for x in r] == list(range(128)) + [128 + k for k in KITS], r
big = max(r, key=lambda x: x[2])
print(f"{len(r)} instruments, {sum(x[2] for x in r) / 1e6:.1f} MB; the biggest {big[1]} {big[2] // 1024} KB, {big[3] * 4 // 1024} KB in memory")
