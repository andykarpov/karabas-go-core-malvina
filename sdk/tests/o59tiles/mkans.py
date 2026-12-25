"""answers of tiles.py for tilehost.c and what it must say of them: mkans.py <folder>: a1.bin a1.txt ..."""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'tools', 'gate'))
import tiles

space = {}
with open(os.path.join(HERE, '..', 'o37burrow', 'pages.py')) as f:
    exec(f.read(), space)
Page = space['Page']
Page.say = lambda self, what: None
crowd = [[x, y, 60, 30, 1 + (x + y) // 10 % 4] for y in range(5, 500, 40) for x in (300, 20, 160)]
plain = Page.info
Page.info = lambda self: {**plain(self), 'o': plain(self)['o'] + (crowd[:40] if self.path() == '/two' else [])}
box = tiles.Tiles(space['Pages'])
asks = [{'k': '1', 'u': 'http://a.example/app'}, {'k': '2', 'a': '1', 'c': '150,30'}, {'k': '3', 'a': '2', 'w': '500', 'h': '300', 'u': 'http://a.example/two'}]
sid = '0'
for n, q in enumerate(asks, 1):
    b = box.answer({'w': '726', 'h': '454', 's': sid, **q}, 'ru')
    out, i, recs = [], 4, []
    while struct.unpack('>I', b[i:i + 4])[0]:
        z = struct.unpack('>I', b[i:i + 4])[0]
        recs.append(zlib.decompress(b[i + 6:i + 6 + z]))
        i += 6 + z
    r = recs[0]
    s, seq, flags, at, w, h, row, rows, cols, no = struct.unpack('>IHHIHIHHHH', r[:26])
    sid = str(s)
    m, k = struct.unpack('>%dH' % (rows * cols), r[26:26 + 2 * rows * cols]), 26 + 2 * rows * cols
    texts = []
    for _ in range(2):
        l = struct.unpack('>H', r[k:k + 2])[0]
        texts.append(r[k + 2:k + 2 + l].decode())
        k += 2 + l
    places = [struct.unpack('>HIHHH', r[k + 12 * j:k + 12 * j + 12]) for j in range(no)]
    out.append('info %d %d %d %d %d %d %d %d %d 1 %s|%s' % (seq, flags, at, w, h, row, rows, cols, no, *texts))
    out.append(' '.join(map(str, m)))
    out.append(' '.join(['places %d 1' % no] + ['%d,%d,%d,%d,%d' % p for p in sorted(places, key=lambda p: (p[1] // 8, p[0]))]))
    for t in recs[1:]:
        slot, tw, th, c = struct.unpack('>HHHH', t[:8])
        lut = struct.unpack('>%dH' % c, t[8:8 + 2 * c])
        out.append('tile %d %d %d %08x' % (slot, tw, th, zlib.crc32(b''.join(struct.pack('>H', lut[v]) for v in t[8 + 2 * c:]))))
    out += ['tiles %d' % (len(recs) - 1), 'broken ones: ok']
    open(os.path.join(sys.argv[1], 'a%d.bin' % n), 'wb').write(b)
    open(os.path.join(sys.argv[1], 'a%d.txt' % n), 'w').write('\n'.join(out) + '\n')
