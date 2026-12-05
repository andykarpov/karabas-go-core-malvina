#!/usr/bin/env python3
"""О4.5 o4drag: each frame's latched sprite 0 and layers against what the run said it must be.
"DRAGCASE name px py dx dy n hx hy l lx ly" is followed by n + 3 lines "GLIDE k S0 en x y base ... W0 en x y
...": the mouse moved (dx, dy) just after latches 0 .. n - 1, so latch k shows min(k, n) steps - one frame
late, never more. The cursor is at the pointer (clamped to 800 x 600) less the hot spot (hx < 0: off);
layer l (>= 0) at (lx, ly) plus the steps. "SPRITECASE on id x y" / "off id": the next case's frames show
sprite id there / not at all.   dragcheck.py <run output>"""
import sys

lines = open(sys.argv[1], errors='replace').read().split('\n')
bad = cases = frames = 0
sprite = None
i = 0
while i < len(lines):
    l = lines[i]
    i += 1
    if l.startswith('SPRITECASE '):
        sprite = l.split()[1:]
        continue
    if not l.startswith('DRAGCASE '):
        continue
    f = l.split()
    v = list(map(int, f[-10:]))
    name = ' '.join(f[1:-10])
    px0, py0, dx, dy, n, hx, hy, lay, lx, ly = v
    got = []
    while i < len(lines) and len(got) < n + 3:
        if lines[i].startswith('GLIDE '):
            got.append(lines[i].split())
        i += 1
    cases += 1
    if len(got) < n + 3:
        print('dragcheck: %s: %d frames of %d' % (name, len(got), n + 3)); bad += 1; continue
    wrong = []
    for g in got:
        k = int(g[1])
        s = min(k, n)
        px = min(max(px0 + s * dx, 0), 799)
        py = min(max(py0 + s * dy, 0), 599)
        spr = {int(g[j][1:]): (int(g[j + 1]), int(g[j + 2]), int(g[j + 3])) for j in range(2, 2 + 5 * 4, 5)}
        win = {int(g[j][1:]): (int(g[j + 1]), int(g[j + 2]), int(g[j + 3])) for j in range(22, 22 + 4 * 8, 4)}
        want = (1, px - hx, py - hy) if hx >= 0 else None
        ok = (spr[0] == want) if want else spr[0][0] == 0
        if lay >= 0:
            ok = ok and win[lay] == (1, lx + s * dx, ly + s * dy)
        if sprite and sprite[0] == 'on':
            ok = ok and spr[int(sprite[1])] == (1, int(sprite[2]), int(sprite[3]))
        if sprite and sprite[0] == 'off':
            ok = ok and spr[int(sprite[1])][0] == 0
        frames += 1
        if not ok:
            wrong.append('%d: cursor %s, layer %s' % (k, spr[0], win.get(lay)))
    if wrong:
        print('dragcheck: %s: frames wrong (%s)' % (name, '; '.join(wrong[:4]))); bad += 1
    sprite = None
print('dragcheck: %d cases, %d frames%s' % (cases, frames, ', each as the mouse one frame before' if not bad else ''))
sys.exit(1 if bad or not cases else 0)
