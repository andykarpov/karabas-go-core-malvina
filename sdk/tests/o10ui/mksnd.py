#!/usr/bin/env python3
"""О10.4 o10ui: the sounds of sound.bas (made here):
a.wav  22050 Hz mono 16 bit, 0.4 s of a square of 441 Hz (50 samples a period)
a.mid  SMF 0, 4 notes of 125 ms on channel 0 (60, 64, 67, 72), then 1 s of nothing (cut by the next PLAY)
a.mod  mkmod.py: 4 channels, seed 5, 1 pattern
    mksnd.py <dir> <mkmod.py>"""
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


def main():
    d, mkmod = sys.argv[1:3]
    n = 22050 * 4 // 10
    data = b''.join(struct.pack('<h', 6000 if (i // 25) % 2 else -6000) for i in range(n))
    hdr = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE' + b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 22050, 44100, 2, 16)
    open(os.path.join(d, 'a.wav'), 'wb').write(hdr + b'data' + struct.pack('<I', len(data)) + data)
    ev = [(0, b'\xff\x51\x03\x07\xa1\x20'), (0, b'\xc0\x00')]    # 500000 us a quarter, 96 ticks: 125 ms = 24
    for k, note in enumerate((60, 64, 67, 72)):
        ev.append((0 if k == 0 else 4, bytes([0x90, note, 0x60])))
        ev.append((20, bytes([0x80, note, 0x40])))
    ev.append((192, b'\xff\x01\x01x'))                          # 1 s later: the end
    b = b''.join(vlq(t) + e for t, e in ev) + b'\x00\xff\x2f\x00'
    open(os.path.join(d, 'a.mid'), 'wb').write(b'MThd' + struct.pack('>IHHH', 6, 0, 1, 96) + b'MTrk' + struct.pack('>I', len(b)) + b)
    subprocess.check_call([sys.executable, mkmod, os.path.join(d, 'a.mod'), '4', '5', '1'])


if __name__ == '__main__':
    main()
