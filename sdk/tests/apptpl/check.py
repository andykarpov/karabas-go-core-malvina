#!/usr/bin/env python3
"""О13.6 apptemplatetest: the window of sdk/template-app (centred, its title and content: 302 x 146 at 249, 219) in the
final frame = ref.png pixel for pixel (Enter was pressed once: «Ещё» counted). --update: write ref.png (after a look)."""
import sys
from PIL import Image

BOX = (249, 219, 551, 365)
shot, ref = sys.argv[1], sys.argv[2]
got = Image.open(shot).convert('RGB').crop(BOX)
if '--update' in sys.argv:
    got.save(ref)
    print('apptemplate: ref.png written')
    sys.exit(0)
want = Image.open(ref).convert('RGB')
diff = sum(1 for a, b in zip(got.getdata(), want.getdata()) if a != b)
if got.size != want.size or diff:
    print(f'apptemplate FAIL: {diff} pixels differ from {ref} ({shot})')
    sys.exit(1)
print('apptemplate OK: built outside the tree, started from the Terminal, Enter pressed «Ещё»')
