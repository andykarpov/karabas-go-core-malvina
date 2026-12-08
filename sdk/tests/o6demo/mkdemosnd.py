#!/usr/bin/env python3
"""О7.4: the demo image's sounds for «Проигрыватель» (Documents/Звуки), generated (nothing taken from elsewhere).

  mkdemosnd.py <out dir> <mkmod.py>

колокольчики.wav: 22050 Hz stereo 16 bit, 10 s, bell-like arpeggios (sines with a decay), left and right apart;
шум.wav: 8 kHz mono 8 bit, 4 s, waves of noise; модуль4.mod / модуль8.mod: tests/o7mod/mkmod.py (4 channels seed 1,
8 channels seed 2: the 16 kHz path); вальс.mid: SMF 1, a small waltz in C (melody, bass, chords, drums), 32 bars."""
import math
import os
import random
import struct
import subprocess
import sys


def wav(path, rate, ch, bits, samples):
    data = bytearray()
    for fr in samples:
        for v in fr:
            if bits == 8:
                data.append(max(0, min(255, 128 + int(v * 127))))
            else:
                data += struct.pack('<h', max(-32768, min(32767, int(v * 32767))))
    bpf = ch * bits // 8
    fmt = struct.pack('<HHIIHH', 1, ch, rate, rate * bpf, bpf, bits)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(data)) + bytes(data)
    open(path, 'wb').write(b'RIFF' + struct.pack('<I', len(body)) + body)


def bells(rate=22050, secs=10):
    notes = [60, 64, 67, 72, 67, 64, 62, 65, 69, 74, 69, 65, 59, 62, 67, 71, 67, 62, 60, 64, 67, 72, 76, 79]
    step = secs / len(notes)
    out = [[0.0, 0.0] for _ in range(rate * secs)]
    for k, n in enumerate(notes):
        f = 440 * 2 ** ((n - 69) / 12)
        at = int(k * step * rate)
        pan = 0.25 + 0.5 * (k % 3) / 2
        for i in range(min(int(rate * 1.6), len(out) - at)):
            t = i / rate
            v = (math.sin(2 * math.pi * f * t) + 0.3 * math.sin(2 * math.pi * f * 2.76 * t) * math.exp(-t * 6)) * math.exp(-t * 2.5) * 0.28
            out[at + i][0] += v * (1 - pan)
            out[at + i][1] += v * pan
    return out


def noise(rate=8000, secs=4):
    r = random.Random(7)
    out, lp = [], 0.0
    for i in range(rate * secs):
        t = i / rate
        lp += (r.uniform(-1, 1) - lp) * 0.2
        out.append([lp * (0.5 + 0.5 * math.sin(2 * math.pi * 0.5 * t)) * 0.9])
    return out


def vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append(0x80 | (v & 0x7F))
        v >>= 7
    return bytes(reversed(out))


def track(events):
    """events: (tick, bytes), any order -> an MTrk chunk"""
    events = sorted(events, key=lambda e: (e[0], e[1][0] & 0xF0 == 0x90))   # offs before ons at a tick
    b, last = b'', 0
    for t, e in events:
        b += vlq(t - last) + e
        last = t
    b += b'\x00\xff\x2f\x00'
    return b'MTrk' + struct.pack('>I', len(b)) + b


def waltz():
    q = 480                             # ticks a quarter; 3/4
    bar = 3 * q
    prog = ['C', 'G7', 'C', 'F', 'C', 'G7', 'Am', 'G7', 'F', 'C', 'Dm', 'G7', 'C', 'F', 'G7', 'C'] * 2
    roots = {'C': 48, 'G7': 43, 'F': 41, 'Am': 45, 'Dm': 50}
    chords = {'C': (60, 64, 67), 'G7': (59, 62, 65), 'F': (60, 65, 69), 'Am': (60, 64, 69), 'Dm': (62, 65, 69)}
    tune = []                           # a bar: a chord tone over two beats, then a step on the third
    shapes = ((2, 1), (1, 2), (2, 0), (0, 1))
    for k, c in enumerate(prog):
        a, b = shapes[k % 4] if k % 8 != 7 else (0, 0)
        hi = [n + 12 for n in chords[c]]
        tune += [(hi[a], 2), (hi[b], 1)] if k % 8 != 7 else [(hi[0], 3)]
    tempo = [(0, b'\xff\x03\x05Waltz'), (0, b'\xff\x51\x03' + struct.pack('>I', 500000)[1:]), (0, b'\xff\x58\x04\x03\x02\x18\x08')]
    mel, bass, chd, drm = [(0, b'\xc0\x0b')], [(0, b'\xc1\x20')], [(0, b'\xc2\x00'), (0, b'\xb2\x07\x50')], []
    t = 0
    for n, d in tune:
        mel += [(t, bytes([0x90, n, 96])), (t + d * q - 20, bytes([0x80, n, 64]))]
        t += d * q
    for k, c in enumerate(prog):
        b0 = k * bar
        bass += [(b0, bytes([0x91, roots[c], 100])), (b0 + q - 10, bytes([0x81, roots[c], 64]))]
        for beat in (1, 2):
            for n in chords[c]:
                chd += [(b0 + beat * q, bytes([0x92, n, 60])), (b0 + beat * q + q // 2, bytes([0x82, n, 64]))]
        drm += [(b0, b'\x99\x24\x6e'), (b0 + 60, b'\x89\x24\x00'), (b0 + q, b'\x99\x2a\x50'), (b0 + q + 60, b'\x89\x2a\x00'),
                (b0 + 2 * q, b'\x99\x2a\x50'), (b0 + 2 * q + 60, b'\x89\x2a\x00')]
    hdr = b'MThd' + struct.pack('>IHHH', 6, 1, 5, q)
    return hdr + track(tempo) + track(mel) + track(bass) + track(chd) + track(drm)


def main():
    d, mkmod = sys.argv[1], sys.argv[2]
    os.makedirs(d, exist_ok=True)
    wav(os.path.join(d, 'колокольчики.wav'), 22050, 2, 16, bells())
    wav(os.path.join(d, 'шум.wav'), 8000, 1, 8, noise())
    subprocess.check_call([sys.executable, mkmod, os.path.join(d, 'модуль4.mod'), '4', '1'])
    subprocess.check_call([sys.executable, mkmod, os.path.join(d, 'модуль8.mod'), '8', '2'])
    open(os.path.join(d, 'вальс.mid'), 'wb').write(waltz())


if __name__ == '__main__':
    main()
