"""О53, by hand: ripcmp.py ours.ppm ref.png out.png: ours | RIPterm's | where they differ; the status line (y >= 334), the pointer and the cursor left out"""
import sys
import numpy as np
from PIL import Image
a = np.array(Image.open(sys.argv[1]).convert('RGB')).astype(int); b = np.array(Image.open(sys.argv[2]).convert('RGB')).astype(int)
d = np.abs(a - b).max(2) > 12
d[334:] = False; d[95:120, 316:332] = False; d[:9, :9] = False
print('differ', int(d.sum()), 'of drawn', int(((a.max(2) > 0) | (b.max(2) > 0))[:334].sum()))
ys, xs = np.nonzero(d)
if len(ys): print('box', xs.min(), ys.min(), xs.max(), ys.max())
for y in range(0, 334, 48):
    print(' '.join('%4d' % d[y:y + 48, x:x + 64].sum() for x in range(0, 640, 64)))
o = np.zeros((350, 640, 3), np.uint8); o[(a.max(2) > 0)] = (90, 90, 90); o[d & (a.max(2) > 0)] = (255, 60, 60); o[d & (b.max(2) > 0) & (a.max(2) == 0)] = (60, 160, 255)
o[d & (a.max(2) == 0) & (b.max(2) == 0)] = 0
Image.fromarray(np.concatenate([a.astype(np.uint8), b.astype(np.uint8), o], 0)).save(sys.argv[3])
