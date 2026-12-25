#!/usr/bin/env python3
"""О6.1 o6sys: the frames of the menu at the sign (OS-API 61; sketch o6-launch.png A) against the same drawn
here: the desktop with the sign lit (MENU_ACC under it), the menu under the bar at 0, 23 as ../o6menu/
menucheck6.py's (rows, a submenu in its place, the marks), the programs' icons read from their MVX2 files
(the 48 x 48 one, 3 x 3 averaged by alpha: the same sums as os/exec/mvx2info.c).

  syscheck.py <frames dir> <run output> <desk.h> <frame.h> <menu.h> <fonts dir> <programs dir>

The run prints "MENUITEM level flags id key mods text icon" (icon: a file in the programs dir, or -), DESK*
lines, then "MENUSHOT name sys sub lit top" before each frame name_000.png."""
import os
import re
import struct
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o6menu', 'o4menu', 'o4font', 'o4deco', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import menucheck6 as M6  # noqa: E402
import menucheck as MC  # noqa: E402
from mvfdraw import font, fill  # noqa: E402
import deskcheck as DK  # noqa: E402

W, H = 800, 600


def def16(win):
    """the common icon (desk_win 24 x 24) at 16 x 16: each 3 x 3 into 2 x 2, weights 2:1 / 1:2 each way, a colour by alpha"""
    wt = ((2, 1, 0), (0, 1, 2))
    ic = np.zeros((16, 16), np.int32)
    for y in range(16):
        for x in range(16):
            sa, sc = 0, [0, 0, 0]
            for j in range(3):
                for i in range(3):
                    w = wt[y & 1][j] * wt[x & 1][i]
                    p = int(win[y // 2 * 3 + j, x // 2 * 3 + i])
                    a = (p >> 12) * w
                    sa += a
                    for c, sh in enumerate((8, 4, 0)):
                        sc[c] += a * (p >> sh & 15)
            if sa:
                ic[y, x] = (sa + 4) // 9 << 12 | (sc[0] + sa // 2) // sa << 8 | (sc[1] + sa // 2) // sa << 4 | (sc[2] + sa // 2) // sa
    return ic


def folder16(path):
    """the folder's icon of wm (os/wm/folder.h, b19_menu.py --c)"""
    v = [int(x, 16) for x in re.findall(r'0x([0-9A-F]{4})', open(path).read().split('{', 1)[1])]
    return np.array(v, np.int32).reshape(16, 16)


def group16(path, k):
    """О44: a group's icon of wm (os/wm/groups.h, o44_groups.py --c): 0 Games, 1.. MVX2_G_*"""
    v = [int(x, 16) for x in re.findall(r'0x([0-9A-F]{4})', open(path).read().split('= {', 1)[1])]
    return np.array(v, np.int32).reshape(-1, 16, 16)[k]


def icon16(path, win):
    """the 16 x 16 icon of an MVX2 program: the common one when it has none"""
    b = open(path, 'rb').read()
    ic = np.zeros((16, 16), np.int32)
    off = struct.unpack('>I', b[56:60])[0]
    if not off:
        return def16(win)
    big = np.array(struct.unpack('>2304H', b[off:off + 4608]), np.int32).reshape(48, 48)
    for y in range(16):
        for x in range(16):
            p = big[3 * y:3 * y + 3, 3 * x:3 * x + 3].flatten()
            a = p >> 12
            sa = int(a.sum())
            if sa:
                r, g, bl = (int((a * (p >> s & 15)).sum()) for s in (8, 4, 0))
                ic[y, x] = (sa + 4) // 9 << 12 | (r + sa // 2) // sa << 8 | (g + sa // 2) // sa << 4 | (bl + sa // 2) // sa
    return ic


def main():
    fdir_frames, run, dh, fh, mh, fdir, pdir = sys.argv[1:8]
    D, IC = DK.desk_h(dh)
    M, marks = MC.menu_h(mh)
    r13, b13 = font(fdir, 'MalvinaSans', 'Regular', 13), font(fdir, 'MalvinaSans', 'Bold', 13)
    b12, r12 = font(fdir, 'MalvinaSans', 'Bold', 12), font(fdir, 'MalvinaSans', 'Regular', 12)
    items, icons, table, val, shots = [], [], [None], {}, []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'MENUITEM':
            raw = b'' if p[6] == '-' else MC.cut63(bytes.fromhex(p[6]))
            items.append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), raw))
            if p[7] == '-':
                icons.append(0)
            elif p[7] == 'FOLDER':          # Б1.9: a directory of /disk/Programs (os/wm/folder.h)
                table.append(folder16(os.path.join(os.path.dirname(dh), 'folder.h')))
                icons.append(len(table) - 1)
            elif p[7].startswith('GROUP'):
                table.append(group16(os.path.join(os.path.dirname(dh), 'groups.h'), int(p[7][5:])))
                icons.append(len(table) - 1)
            else:
                table.append(icon16(os.path.join(pdir, p[7]), IC['win']))
                icons.append(len(table) - 1)
        elif p[0] in ('DESKCLOCK', 'DESKBAR', 'DESKDOCK'):
            val[p[0]] = p[1:]
        elif p[0] == 'MENUSHOT':
            shots.append(p[1:])
    if len(val) != 3 or not items or len(shots) < 2:
        print('syscheck: no MENUITEM / DESK* / 2 MENUSHOT lines')
        sys.exit(1)
    M6.icon = lambda q: table[q]
    bad = 0
    for shot in shots:
        ref = np.zeros((H, W, 3), np.int32)
        DK.desk(ref, D, IC, (r13, b13, b12, r12), val, None)
        fill(ref, 0, 0, 32, 23, M['ACC'])   # the sign's menu open: the sign lit
        DK.blend(ref, IC['logo'], 6, 2)
        sub, hot, top = int(shot[2]), int(shot[3]), int(shot[4])
        mn = M6.Menu6(items, icons, M, marks, r13, b13)
        rows = mn.rows(0, sub)
        mw, mhh = mn.size(rows, sub)
        room = H - 23 - 4
        scr = mhh > room
        if scr:
            mhh = room
        MC.shadow(ref, 0, 23, mw, mhh)
        mn.draw6(ref, 0, 23, mw, mhh, rows, hot, top, scr, sub)
        bad += MC.compare(fdir_frames, shot[0], ref)
    if bad:
        sys.exit(1)
    print('syscheck: %d frames (the menu at the sign, "Программы" in its place with the programs\' icons from their files) the same as drawn '
          'here by the blitter\'s and the compositor\'s formulas, pixel by pixel' % len(shots))


if __name__ == '__main__':
    main()
