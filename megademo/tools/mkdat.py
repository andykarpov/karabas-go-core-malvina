#!/usr/bin/env python3
"""The big pictures of the megademo in a file beside the program (read by res.c): mkdat.py out.dat out.h name=file ...
"SHKD", a sum of everything after it (the program knows it: a file of another build is refused), how many; then 24 bytes each: the
name (16), where it begins (a multiple of 512), its length; big-endian."""
import struct, sys, zlib
items = [a.split('=') for a in sys.argv[3:]]; at = 12 + 24 * len(items); head, body = b'', b''; at0 = (at + 511) & ~511; pos = at0
for n, f in items: d = open(f, 'rb').read(); head += struct.pack('>16sII', n.encode(), pos, len(d)); d += bytes(-len(d) & 511); body += d; pos += len(d)
rest = struct.pack('>I', len(items)) + head; rest += bytes(at0 - 8 - len(rest)) + body; s = zlib.crc32(rest)
open(sys.argv[1], 'wb').write(b'SHKD' + struct.pack('>I', s) + rest); h = '/* made by tools/mkdat.py */\n#define DAT_SUM 0x%08Xu\n' % s
try: old = open(sys.argv[2]).read()
except OSError: old = ''
if old != h: open(sys.argv[2], 'w').write(h)
print(sys.argv[1], pos, 'bytes, sum %08X' % s)
