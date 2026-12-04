#!/usr/bin/env python3
"""О2: the file pack of the OS image (until О3 brings files): the programs and libraries exec can load.
  "MVPK", uint32 count, then per file { char name[24] (zero-padded), uint32 offset (from the pack's
  start), uint32 size }, then the files, each on 4. Big-endian.
usage: mkpack.py out.pak NAME=FILE ..."""
import struct, sys

out, items = sys.argv[1], [a.split('=', 1) for a in sys.argv[2:]]
for n, _ in items:
    if not 0 < len(n.encode()) < 24: sys.exit(f'mkpack: name "{n}": 1..23 bytes')
data, table = b'', []
head = 8 + 32 * len(items)
for n, f in items:
    b = open(f, 'rb').read()
    table.append((n, head + len(data), len(b)))
    data += b.ljust((len(b) + 3) & ~3, b'\0')
pk = b'MVPK' + struct.pack('>I', len(items))
pk += b''.join(n.encode().ljust(24, b'\0') + struct.pack('>II', o, s) for n, o, s in table)
open(out, 'wb').write(pk + data)
print(f'mkpack: {out}: {len(items)} files, {len(pk + data)} bytes')
