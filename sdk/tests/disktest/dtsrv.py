#!/usr/bin/env python3
"""The PC's end of disktest: its report on the screen, the pieces it sends compared with FILE.   dtsrv.py ADDRESS PORT FILE [once]"""
import socket, sys, time
good = open(sys.argv[3], 'rb').read()
s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind((sys.argv[1], int(sys.argv[2])))
s.listen(1)
def crc(b):
    import zlib
    w = 0
    for i in range(0, len(b), 16384):
        w = ((w << 1 | w >> 31) & 0xffffffff) ^ zlib.crc32(b[i:i + 16384])
    return w
print('port %d; the right sums: %08x' % (s.getsockname()[1], crc(good)), flush=True)
while True:
    c, who = s.accept()
    f, n, bad = c.makefile('rb'), 0, 0
    print(time.strftime('%H:%M:%S'), 'connected', who[0], flush=True)
    try:
        while (l := f.readline(300)):
            if l.startswith(b'DAT '):
                at, k = map(int, l.split()[1:3])
                if k > 16384:
                    break
                b = f.read(k)
                n += len(b)
                for i, (x, y) in enumerate(zip(b, good[at:at + k])):
                    if x != y:
                        bad += 1
                        print('  RECEIVED: file %06x: %02x, must be %02x' % (at + i, x, y), flush=True)
            else:
                print(time.strftime('%H:%M:%S'), l.decode(errors='replace').rstrip().removeprefix('LOG '), flush=True)
    except OSError as e:
        print(e)
    print(time.strftime('%H:%M:%S'), 'closed: %d bytes received, %d wrong' % (n, bad), flush=True)
    c.close()
    if len(sys.argv) > 4:
        break
