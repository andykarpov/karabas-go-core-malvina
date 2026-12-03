#!/usr/bin/env python3
"""Disk image with a checkable pattern for the board test (sw/test/boardtest.c):
sector n = big-endian long n, then bytes (n + i) & 255 for i = 4..511.
usage: mkdiskimg.py OUT.img MEGABYTES"""
import struct, sys

out, mb = sys.argv[1], int(sys.argv[2])
with open(out, 'wb') as f:
    for n in range(mb * 2048):
        f.write(struct.pack('>I', n) + bytes((n + i) & 255 for i in range(4, 512)))
