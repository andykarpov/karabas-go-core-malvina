#!/usr/bin/env python3
"""The word MALVINA as solid letters -> art/logo3.c: outlines (walls, with their normals) and convex pieces of the face.
Usage: mklogo.py out.c"""
import math, sys
H = 120
L = {  # width, outlines (clockwise on the screen, y up; a hole the other way), pieces of the face
 'M': (104, [[(0,0),(0,H),(24,H),(52,62),(80,H),(104,H),(104,0),(80,0),(80,76),(52,36),(24,76),(24,0)]],
       [[0,1,2,11],[2,3,9,10],[3,4,8,9],[4,5,6,7]]),
 'A': (100, [[(0,0),(37,H),(63,H),(100,0),(75,0),(68,24),(32,24),(25,0)], [(39,46),(61,46),(50,84)]],
       [[0,1,10,7],[1,2,10],[2,3,4,10],[6,8,9,5]]),
 'L': (72, [[(0,0),(0,H),(24,H),(24,23),(72,23),(72,0)]], [[0,1,2,3],[0,3,4,5]]),
 'V': (100, [[(38,0),(0,H),(26,H),(50,36),(74,H),(100,H),(62,0)]], [[0,1,2,3],[0,3,6],[3,4,5,6]]),
 'I': (24, [[(0,0),(0,H),(24,H),(24,0)]], [[0,1,2,3]]),
 'N': (92, [[(0,0),(0,H),(24,H),(68,42),(68,H),(92,H),(92,0),(68,0),(24,78),(24,0)]], [[0,1,2,9],[2,3,7,8],[4,5,6,7]]),
}
WORD, GAP = 'MALVINA', 12
W = sum(L[c][0] for c in WORD) + GAP * (len(WORD) - 1)
pts, walls, faces, letters, x0 = [], [], [], [], -W // 2
for c in WORD:
    w, outs, fs = L[c]
    p0, w0, f0 = len(pts), len(walls), len(faces)
    for o in outs:
        b = len(pts)
        pts += [(x0 + x, y - H // 2) for x, y in o]
        for i in range(len(o)):
            (ax, ay), (bx, by) = o[i], o[(i + 1) % len(o)]
            n = math.hypot(bx - ax, by - ay)
            walls.append((b + i, b + (i + 1) % len(o), round(-(by - ay) / n * 16384), round((bx - ax) / n * 16384)))
    for f in fs: faces.append([p0 + i for i in (f + [f[-1]])[:4]])
    letters.append((x0 + w // 2, p0, len(pts), w0, len(walls), f0, len(faces)))
    x0 += w + GAP
with open(sys.argv[1], 'w') as f:
    f.write('/* made by tools/mklogo.py: do not edit */\n#include "solid.h"\n')
    for t, n, d in (('int16_t', 'l3_pt', pts), ('wall_t', 'l3_wall', walls), ('uint8_t', 'l3_face', faces), ('letter_t', 'l3_letter', letters)):
        dim = '[%d]' % len(d) + ('[%d]' % len(d[0]) if t in ('int16_t', 'uint8_t') else '')
        f.write('const %s %s%s = {\n' % (t, n, dim) + ''.join('{%s},\n' % ','.join(map(str, r)) for r in d) + '};\n')
print('width', W, 'points', len(pts), 'walls', len(walls), 'faces', len(faces))
