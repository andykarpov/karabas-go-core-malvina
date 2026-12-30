#!/usr/bin/env python3
"""О70 o70share: what is on the card before the test. mkcard.py <folder> [<the card's zone, seconds>]"""
import os, random, sys
d = sys.argv[1]
zone = int(sys.argv[2]) if len(sys.argv) > 2 else 0


def put(name, b, t=1672628646):          # 2023-01-02 03:04:06 UTC
    p = os.path.join(d, name)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb') as f:
        f.write(b)
    os.utime(p, (t + zone, t + zone))


put('readme.txt', b'The first line here.\n')
put('big.bin', random.Random(1).randbytes(200000))
put('Привет мир.txt', b'privet\n')
put('Місто.txt', 'місто'.encode()[:9])
os.makedirs(os.path.join(d, 'Music'), exist_ok=True)
for i in range(700):
    put('many/File number %03d of a folder.dat' % i, b'%d\n' % i)
