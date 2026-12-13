#!/usr/bin/env python3
"""Н2.2 n2play: the files of the image. a.wav: 3 s, 44.1 kHz, 16 bit stereo, a LIST chunk before "data" (the frames:
a pattern near full scale, each sample its own); m.xm (5001 bytes: "Extended Module: ..."), m.mod (2002), bad.xm (3000,
no XM header).   mkfiles.py <dir>"""
import struct
import sys

d = sys.argv[1]
F = 132300
data = bytearray(4 * F)
for i in range(F):
    left = ((i * 7919) & 0x7FFF) | (0x8000 if i & 1 else 0)
    right = ((i * 104729 + 12345) & 0x7FFF) | (0x8000 if i & 2 else 0)
    struct.pack_into('<HH', data, 4 * i, left, right)
fmt = struct.pack('<HHIIHH', 1, 2, 44100, 44100 * 4, 4, 16)
lst = b'LIST' + struct.pack('<I', 18) + b'INFOISFT' + struct.pack('<I', 6) + b'mvtst\0'
body = b'WAVE' + b'fmt ' + struct.pack('<I', 16) + fmt + lst + b'data' + struct.pack('<I', len(data)) + bytes(data)
open(d + '/a.wav', 'wb').write(b'RIFF' + struct.pack('<I', len(body)) + body)
open(d + '/a.pcm', 'wb').write(bytes(data))
xm = b'Extended Module: n2play' + bytes((i * 13) & 255 for i in range(5001 - 23))
open(d + '/m.xm', 'wb').write(xm)
open(d + '/m.mod', 'wb').write(bytes((i * 5) & 255 for i in range(2002)))
open(d + '/bad.xm', 'wb').write(bytes((i * 3 + 1) & 255 for i in range(3000)))
