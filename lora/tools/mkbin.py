#!/usr/bin/env python3
"""The songs' bytes (art/song<n>.c) as files for lora.dat: mkbin.py <dir> art/song1.c ..."""
import re, sys, os
for f in sys.argv[2:]:
    t = open(f).read(); b = bytes(int(x) for x in re.findall(r'\d+', t[t.index('{') + 1:t.rindex('}')])); open('%s/%s.bin' % (sys.argv[1], os.path.basename(f)[:-2]), 'wb').write(b)
