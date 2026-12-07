#!/usr/bin/env python3
"""О7.1 o7snd: the SND output of the emulator (--wav) against the same mix done here by OS-API 62's rules.

  sndcheck.py <out.wav>

The wav: silence, segment A (three streams started in one block: S16 stereo 48 kHz seed 1; S16 mono 22050 Hz seed 2,
volume 128; U8 stereo 8 kHz seed 3, volume 200 / 60), silence, segment B (S16 stereo 48 kHz seed 4, volume 256 / 100,
master 128: VOL 127), silence, segment D (S16 stereo 48 kHz seed 5, while BLK moves sectors). The frames' bytes: tests/o7snd/sndmain.c's generator. A segment starts at its first frame not
silent; after its frames, silence until the next one."""
import struct
import sys


def rnd_bytes(seed, n):
    out = bytearray(n)
    for i in range(n):
        seed = (seed * 1103515245 + 12345) & 0xFFFFFFFF
        out[i] = (seed >> 8) & 255
    return bytes(out)


def s16(b, i):
    v = b[i] << 8 | b[i + 1]
    return v - 65536 if v & 0x8000 else v


class Stream:
    def __init__(self, rate, ch, fmt, data, vl=256, vr=256):
        self.ch, self.fmt, self.vl, self.vr = ch, fmt, vl, vr
        self.step = (rate << 16) // 48000
        bpf = (2 if fmt == 0 else 1) * ch
        self.frames = [self.frame(data, k * bpf) for k in range(len(data) // bpf)]
        self.frames = [((l * vl) >> 8 if vl != 256 else l, (r * vr) >> 8 if vr != 256 else r) for l, r in self.frames]   # the volume first
        self.pos, self.frac = 0, 0

    def frame(self, d, i):
        if self.fmt == 1:
            l = (d[i] - 128) << 8
            r = (d[i + 1] - 128) << 8 if self.ch == 2 else l
        else:
            l = s16(d, i)
            r = s16(d, i + 2) if self.ch == 2 else l
        return l, r

    def next(self):
        """one 48 kHz frame or None (drained)"""
        count = len(self.frames) - self.pos
        if count <= 0:
            return None
        l, r = self.frames[self.pos]
        if self.frac:
            l1, r1 = self.frames[self.pos + 1] if count > 1 else (l, r)
            f = self.frac >> 1                  # one 16 x 16 multiply a channel (os/snd/snd.c)
            l += (((l1 - l) >> 1) * f) >> 14
            r += (((r1 - r) >> 1) * f) >> 14
        self.frac += self.step
        adv = self.frac >> 16
        self.frac &= 0xFFFF
        self.pos += min(adv, count)
        return l, r


def mix(streams, vol=255):
    out = []
    while True:
        fr = [s.next() for s in streams]
        if all(f is None for f in fr):
            return out
        l = sum(f[0] for f in fr if f)
        r = sum(f[1] for f in fr if f)
        l, r = max(-32768, min(32767, l)), max(-32768, min(32767, r))
        out.append(((l * (vol + 1)) >> 8, (r * (vol + 1)) >> 8))


def main():
    raw = open(sys.argv[1], 'rb').read()
    assert raw[:4] == b'RIFF' and raw[36:40] == b'data', 'not the emulator wav'
    n = struct.unpack('<I', raw[40:44])[0] // 4
    got = struct.unpack('<%dh' % (2 * n), raw[44:44 + 4 * n])
    got = list(zip(got[0::2], got[1::2]))
    want = {
        'A': mix([Stream(48000, 2, 0, rnd_bytes(1, 4800 * 4)), Stream(22050, 1, 0, rnd_bytes(2, 2205 * 2), 128, 128),
                  Stream(8000, 2, 1, rnd_bytes(3, 800 * 2), 200, 60)]),
        'B': mix([Stream(48000, 2, 0, rnd_bytes(4, 2400 * 4), 256, 100)], vol=127),
        'D': mix([Stream(48000, 2, 0, rnd_bytes(5, 4800 * 4))])}
    k, bad = 0, 0
    for name in ('A', 'B', 'D'):
        w = want[name]
        while k < n and got[k] == (0, 0):
            k += 1
        seg = got[k:k + len(w)]
        if seg != w:
            i = next((i for i in range(min(len(seg), len(w))) if seg[i] != w[i]), min(len(seg), len(w)))
            print('sndcheck: segment %s (%d frames from %d): differs at frame %d: emulator %s, here %s'
                  % (name, len(w), k, i, seg[i] if i < len(seg) else None, w[i] if i < len(w) else None))
            bad += 1
            break
        k += len(w)
        tail = got[k:k + 256]
        if any(f != (0, 0) for f in tail):
            print('sndcheck: segment %s: not silence after its %d frames' % (name, len(w)))
            bad += 1
            break
        print('sndcheck: segment %s: %d frames the same sample by sample' % (name, len(w)))
    if not bad and any(f != (0, 0) for f in got[k:]):
        print('sndcheck: sound after segment D')
        bad += 1
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
