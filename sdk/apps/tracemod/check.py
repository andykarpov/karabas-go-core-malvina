#!/usr/bin/env python3
"""О70.2: check.py x.elf [slots]: what the ZiFi32's firmware wants of a module (its smb_host_resolver.cpp, smb_resolve_image)."""
import struct
import sys

d = open(sys.argv[1], 'rb').read()


def no(why):
    sys.exit('tracemod: the firmware would not take it: ' + why)


if d[:7] != b'\x7fELF\1\1\1' or struct.unpack_from('<HHI', d, 16) != (3, 94, 1):
    no('not an Xtensa PIE')
entry, _, shoff = struct.unpack_from('<III', d, 24)
size, num, stri = struct.unpack_from('<HHH', d, 46)
S = [struct.unpack_from('<10I', d, shoff + i * size) for i in range(num)]     # name type flags addr offset size link info align entsize
names = [d[S[stri][4] + s[0]:].split(b'\0')[0].decode() for s in S]
loaded = [s for s in S if s[3] and s[1] in (1, 8)]
kinds = [8 if s[1] == 8 else 1 if s[2] & 4 else 2 if s[2] & 1 else 4 for s in loaded]
if len(set(kinds)) != len(kinds) or any(s[3] != s[4] or not s[5] or s[8] < 4 for s in loaded):
    no('its sections: ' + ' '.join(names))
text = loaded[kinds.index(1)]
if not text[3] <= entry < text[3] + text[5]:
    no('its entry')
meta = [s for s, n in zip(S, names) if n == '.smbmeta']
if len(meta) != 1 or meta[0][3] or meta[0][5] != 20:
    no('.smbmeta')
magic, major, minor, slots, z = struct.unpack_from('<8sHHII', d, meta[0][4])
if (magic, major, z) != (b'SMBABI02', 1, 0) or minor > 1 or not slots or len(sys.argv) > 2 and slots != int(sys.argv[2]):
    no('its ABI')
rel = [s for s in S if s[1] == 4 and s[3]]
if len(rel) != 1 or rel[0][9] != 12:
    no('its relocations')
seen = set()
for i in range(rel[0][4], rel[0][4] + rel[0][5], 12):
    at, info, add = struct.unpack_from('<III', d, i)
    if info != 5 or add or at % 4 or at in seen or not any(s[1] != 8 and s[3] <= at and at + 4 <= s[3] + s[5] for s in loaded):
        no('a relocation at %x' % at)
    seen.add(at)
    to, = struct.unpack_from('<I', d, at)
    if not any(s[3] <= to < s[3] + s[5] for s in loaded) and not (to >= 0xf1000000 and to % 4 == 0 and (to - 0xf1000000) // 4 < slots):
        no('an address %x' % to)
print('tracemod: %d bytes, code %d, %d relocations, %d slots' % (len(d), text[5], len(seen), slots))
