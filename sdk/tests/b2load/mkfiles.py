#!/usr/bin/env python3
"""Б2.1 b2load: the files the measurement plays (made here, no third-party songs).
    mkfiles.py <dir> <mkmod.py>
long.mod  4 channels, mkmod.py seed 11, 6 patterns, its order played twice (about 58 s: all the phases, Б2.3 "busy" last)
long.wav  22050 Hz stereo 16 bit, 50 s (a saw and a square: never silent)
long.mid  SMF 0, 120 bpm, a note on / off every 1/8 (125 ms) for 40 s on channel 0
big.bin   1 MB for the disk load (another program reading it again and again)
pic.jpg   docs/sketches/o7-media.png as a JPEG (View decodes it: the "apps" phase)"""
import os
import struct
import subprocess
import sys


def vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append(0x80 | (v & 0x7F))
        v >>= 7
    return bytes(reversed(out))


def midi():
    ev = [(0, b'\xff\x51\x03\x07\xa1\x20'), (0, b'\xc0\x00')]   # 500000 us a quarter
    for k in range(320):                                         # 96 ticks a quarter: 1/8 = 48 ticks
        n = 60 + k % 12
        ev.append((0 if k == 0 else 24, bytes([0x90, n, 0x60])))
        ev.append((24, bytes([0x80, n, 0x40])))
    b = b''.join(vlq(d) + e for d, e in ev) + b'\x00\xff\x2f\x00'
    return b'MThd' + struct.pack('>IHHH', 6, 0, 1, 96) + b'MTrk' + struct.pack('>I', len(b)) + b


def wav(path, rate=22050, secs=50):
    n = rate * secs
    data = bytearray()
    for i in range(n):
        l = ((i * 3) % 400) * 40 - 8000
        r = 6000 if (i // 50) % 2 else -6000
        data += struct.pack('<hh', l, r)
    hdr = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE' + b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 2, rate, rate * 4, 4, 16)
    open(path, 'wb').write(hdr + b'data' + struct.pack('<I', len(data)) + data)


def main():
    d, mkmod = sys.argv[1:3]
    os.makedirs(d, exist_ok=True)
    m = os.path.join(d, 'long.mod')
    subprocess.check_call([sys.executable, mkmod, m, '4', '11', '6'])
    b = bytearray(open(m, 'rb').read())       # Б2.3: mkmod's order is 6 positions (~29 s, ended in "apps"): played twice
    n = b[950]
    b[950] = 2 * n
    b[952 + n:952 + 2 * n] = b[952:952 + n]
    open(m, 'wb').write(b)
    wav(os.path.join(d, 'long.wav'))
    open(os.path.join(d, 'long.mid'), 'wb').write(midi())
    from PIL import Image
    Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../docs/sketches/o7-media.png')).convert('RGB').save(
        os.path.join(d, 'pic.jpg'), quality=85)
    open(os.path.join(d, 'big.bin'), 'wb').write(bytes((i * 7) & 255 for i in range(1 << 20)))


if __name__ == '__main__':
    main()
