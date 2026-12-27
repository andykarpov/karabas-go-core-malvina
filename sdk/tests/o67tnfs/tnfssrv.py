#!/usr/bin/env python3
"""О67: a TNFS server of the tests (made-up files), UDP on 127.0.0.1. Prints "port N" and serves until killed.
   tnfssrv.py <mode> [<log> [<port>]]
modes: ok; lossy (each 3rd answer by chance is lost, a lost one is sent again for the same number, as tnfsd does); deaf (each 3rd REQUEST by
chance is lost); norepeat (as lossy, but what is asked again is done again: a poor server); twice (each answer twice, and one of a foreign
number before it); forget (the session dies after each 25 requests); plain (no OPENDIRX: silence); nosys (no OPENDIRX: ENOSYS);
busy (each 4th: EAGAIN, 60 ms); short (a file ends before its size); bad (names without an end); cut (READ's count over its data);
mute (nothing at all); slow (each answer 1.4 s of corehost.c's time late)."""
import fnmatch
import random
import socket
import struct
import sys
import threading

MODE = sys.argv[1]
LOG = open(sys.argv[2], 'w', buffering=1) if len(sys.argv) > 2 else None
T0 = 1617667200                                 # 2021-04-06


def blob(n, seed):
    return random.Random(seed).randbytes(n)


FILES = {'/readme.txt': b'A server of the tests.\n' * 3, '/empty.dat': b'', '/games/c/C.D.U.tap': blob(43000, 1), '/games/c/exact.bin': blob(1024, 2),
         '/games/c/one.bin': b'x', '/games/c/Café.tap': blob(700, 3), '/odd/a:b?.txt': b'odd', '/odd/up.': b'up'}
FILES.update({'/games/c/Game_%03d.tap' % k: blob(100 + k, k) for k in range(300)})
RAW = {k.encode(): v for k, v in FILES.items()}
RAW[b'/odd/caf\xe9.txt'] = b'latin'


def folder(p):
    p = b'/' + p.strip(b'/')
    pre = p.rstrip(b'/') + b'/'
    d, f = set(), []
    for k, v in RAW.items():
        if k.startswith(pre):
            rest = k[len(pre):]
            if b'/' in rest:
                d.add(rest.split(b'/')[0])
            else:
                f.append((0, rest, len(v)))
    if not d and not f:
        return None
    return [(1, n, 4096) for n in sorted(d, key=bytes.lower)] + sorted(f, key=lambda e: e[1].lower())


class Session:
    def __init__(self):
        self.last = None
        self.h = {}
        self.n = 0


S = {}
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(('127.0.0.1', int(sys.argv[3]) if len(sys.argv) > 3 else 0))
print('port', s.getsockname()[1], flush=True)
seen = 0
LUCK = random.Random(67)


def handle(ses, cmd, b):
    def new(v):
        k = next(i for i in range(256) if i not in ses.h)
        ses.h[k] = v
        return bytes([k])
    if cmd == 0x17:
        if MODE == 'plain':
            return None
        if MODE == 'nosys':
            return b'\x16'
        pat, path = b[4:].split(b'\0')[:2]
        e = folder(path)
        if e is None:
            return b'\x02'
        if pat:
            e = [x for x in e if not x[0] and fnmatch.fnmatchcase(x[1].lower(), pat.lower())]
        return b'\0' + new([e, 0]) + struct.pack('<H', len(e))
    if cmd == 0x10:
        e = folder(b.split(b'\0')[0])
        return b'\x02' if e is None else b'\0' + new([[(1, b'.', 0), (1, b'..', 0)] + e, 0])
    if cmd in (0x18, 0x11, 0x12, 0x21, 0x23, 0x25) and b[0] not in ses.h:
        return b'\x06'
    if cmd in (0x12, 0x23):
        del ses.h[b[0]]
        return b'\0'
    if cmd == 0x11:
        h = ses.h[b[0]]
        if h[1] >= len(h[0]):
            return b'\x21'
        h[1] += 1
        return b'\0' + h[0][h[1] - 1][1] + b'\0'
    if cmd == 0x18:
        h = ses.h[b[0]]
        if h[1] >= len(h[0]):
            return b'\x21'
        out, c, at = b'', 0, h[1]
        while h[1] < len(h[0]):
            f, n, z = h[0][h[1]]
            r = struct.pack('<BIII', f, z, T0, T0) + n + b'\0'
            if len(out) + len(r) > 508:
                break
            out += r
            c += 1
            h[1] += 1
        if MODE == 'bad':
            out = out[:-1] + b'x'
        return b'\0' + bytes([c, h[1] >= len(h[0])]) + struct.pack('<H', at) + out
    if cmd == 0x29:
        p = b[4:].split(b'\0')[0]
        if b[0] != 1 or b[1]:
            return b'\x09'
        return b'\0' + new([RAW[p], 0]) if p in RAW else b'\x02'
    if cmd == 0x25:
        ses.h[b[0]][1] = struct.unpack('<i', b[2:6])[0]
        return b'\0'
    if cmd == 0x21:
        h = ses.h[b[0]]
        end = len(h[0]) // 2 if MODE == 'short' else len(h[0])
        d = h[0][h[1]:min(end, h[1] + min(512, struct.unpack('<H', b[1:3])[0]))]
        h[1] += len(d)
        return b'\0' + struct.pack('<H', len(d) + (300 if MODE == 'cut' else 0)) + d if d else b'\x21'
    return b'\x16'


while True:
    q, who = s.recvfrom(2048)
    seen += 1
    if len(q) < 4 or MODE == 'mute':
        continue
    sid, seq, cmd = struct.unpack('<HBB', q[:4])
    if LOG:
        print('%02x' % cmd, sid, seq, q[4:60], file=LOG)
    if MODE == 'deaf' and LUCK.random() < 1 / 3:
        continue
    if cmd == 0:
        sid = random.randrange(1, 65536)
        S[sid] = Session()
        S[sid].last = seq
        s.sendto(struct.pack('<HBB', sid, seq, 0) + b'\0\x02\x01' + struct.pack('<H', 1000), who)
        continue
    if sid not in S:
        s.sendto(struct.pack('<HBB', 0, seq, cmd) + b'\xff', who)
        continue
    ses = S[sid]
    ses.n += 1
    if cmd == 1:
        del S[sid]
        continue
    if MODE == 'forget' and ses.n > 25:
        del S[sid]
        s.sendto(struct.pack('<HBB', 0, seq, cmd) + b'\xff', who)
        continue
    if MODE == 'busy' and seen % 4 == 0:
        s.sendto(struct.pack('<HBB', sid, seq, cmd) + b'\x07' + struct.pack('<H', 60), who)
        continue
    if seq != ses.last or MODE == 'norepeat':
        r = handle(ses, cmd, q[4:])
        ses.ans = None if r is None else struct.pack('<HBB', sid, seq, cmd) + r
        ses.last = seq
    if ses.ans is None or (MODE in ('lossy', 'norepeat') and LUCK.random() < 1 / 3):
        continue
    if MODE == 'slow':
        threading.Timer(1.4 / 50, s.sendto, (ses.ans, who)).start()
        continue
    if MODE == 'twice':
        s.sendto(struct.pack('<HBB', sid, seq - 1 & 255, cmd) + b'\0garbage', who)
        s.sendto(ses.ans, who)
    s.sendto(ses.ans, who)
