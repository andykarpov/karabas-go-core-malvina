#!/usr/bin/env python3
"""О4.5 o4drag: each frame's latched sprite 0 and layers against what the run said it must be.
"DRAGCASE name px py dx dy n hx hy sh l lx ly late" is followed by n + 3 lines "GLIDE k S0 en x y base ... W0 en x y
...": the mouse moved (dx, dy) just after latches 0 .. n - 1, so latch k shows min(k, n) steps - one frame
late, never more. The cursor is at the pointer (clamped to 800 x 600) less the hot spot (hx < 0: off),
its picture shape sh of "CURSORS b0 .. b6" (-1: none of them); layer l (>= 0; 9: any) at (lx, ly) plus the
steps. late: so from a frame k0 on (printed: the start of a drag through wm), not from the first. "SPRITECASE on id x y" / "off id": the next case's frames show
sprite id there / not at all.   dragcheck.py <run output>"""
import sys

lines = open(sys.argv[1], errors='replace').read().split('\n')
bad = cases = frames = 0
sprite = None
bases = []
late_k0 = []
i = 0
while i < len(lines):
    l = lines[i]
    i += 1
    if l.startswith('CURSORS '):
        bases = [int(x, 16) for x in l.split()[1:]]
        continue
    if l.startswith('SPRITECASE '):
        sprite = l.split()[1:]
        continue
    if not l.startswith('DRAGCASE '):
        continue
    f = l.split()
    v = list(map(int, f[-12:]))
    name = ' '.join(f[1:-12])
    px0, py0, dx, dy, n, hx, hy, sh, lay, lx, ly, late = v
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
        spr = {int(g[j][1:]): (int(g[j + 1]), int(g[j + 2]), int(g[j + 3]), int(g[j + 4], 16)) for j in range(2, 2 + 5 * 4, 5)}
        win = {int(g[j][1:]): (int(g[j + 1]), int(g[j + 2]), int(g[j + 3])) for j in range(22, 22 + 4 * 8, 4)}
        want = (1, px - hx, py - hy) if hx >= 0 else None
        ok = (spr[0][:3] == want) if want else spr[0][0] == 0
        if want:
            ok = ok and (spr[0][3] == bases[sh] if sh >= 0 else spr[0][3] not in bases)
        lw = (1, lx + s * dx, ly + s * dy)
        if lay == 9:
            ok = ok and any(win[w] == lw for w in range(7))
        elif lay >= 0:
            ok = ok and win[lay] == lw
        if sprite and sprite[0] == 'on':
            ok = ok and spr[int(sprite[1])][:3] == (1, int(sprite[2]), int(sprite[3]))
        if sprite and sprite[0] == 'off':
            ok = ok and spr[int(sprite[1])][0] == 0
        frames += 1
        if not ok:
            wrong.append('%d: cursor %s, layer %s' % (k, spr[0], win.get(lay) if lay != 9 else [win[w] for w in range(7) if win[w][0]]))
    if late and wrong:              # from k0 on: the frames after the last wrong one
        k0 = int(wrong[-1].split(':')[0]) + 1
        if k0 <= n - 10:
            late_k0.append(k0)
            print('dragcheck: %s: as the mouse from frame %d of %d (the press through wm)' % (name, k0, n))
            wrong = []
    if wrong:
        print('dragcheck: %s: frames wrong (%s)' % (name, '; '.join(wrong[:4]))); bad += 1
    sprite = None
print('dragcheck: %d cases, %d frames%s' % (cases, frames, ', each as the mouse one frame before' if not bad else ''))
sys.exit(1 if bad or not cases else 0)
