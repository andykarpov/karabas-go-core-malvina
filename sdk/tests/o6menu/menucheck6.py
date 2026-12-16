#!/usr/bin/env python3
"""О6.1 o6menu: the frames of menus with icons and longer than the screen against the same drawn here
(OS-API 61): ../o4menu/menucheck.py's menu (rows, widths, the marks, the shadow), plus an item's icon
(16 x 16 ARGB4444 by the test's formula, BLEND) with all texts at 32, and the scroll: a menu taller than its
room is cut to it, the rows from the top row shown between 20 and 20 from the bottom, arrows (5 rows of
MENU_BACK) while rows are above / below.

  menucheck6.py <frames dir> <run output> <desk.h> <frame.h> <menu.h> <fonts dir>

The run prints MENUITEM / CTXITEM lines as o4menu's with the icon's number at the end (0: none), DESK* and
DECOWIN lines, then "MENUSHOT name bar title sub lit top" or "MENUSHOT name ctx x y lit top" before each
frame name_000.png."""
import os
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'o4menu'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4font'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4deco'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4desk'))
import menucheck as MC  # noqa: E402
from mvfdraw import font, text, fill, mask  # noqa: E402
import decocheck as DC  # noqa: E402
import deskcheck as DK  # noqa: E402

W, H = 800, 600
WHITE = 0xFFFFFFFF


def icon(q):
    ic = np.zeros((16, 16), np.int32)
    for j in range(16):
        for i in range(16):
            a = 15 if 2 <= i < 14 and 2 <= j < 14 else 7 if 1 <= i < 15 and 1 <= j < 15 else 0
            ic[j, i] = a << 12 | (q * 5 % 16) << 8 | (i + q) % 16 << 4 | (j * 2) % 16
    return ic


class Menu6(MC.Menu):
    def __init__(self, items, icons, *a):
        super().__init__(items, *a)
        self.icons = icons

    def tx(self, rows):
        return 32 if any(k >= 0 and self.icons[k] for k in rows) else 28

    def size(self, rows, sub):
        tx, w, h = self.tx(rows), 160, 8
        for k in rows:
            h += self.rh(k)
            if self.line(k):
                continue
            if k == -2:                     # a submenu's way back: its title in bold
                w = max(w, tx + MC.width(self.b13, self.it[sub][5]) + 12)
                continue
            lv, fl, iid, key, mods, raw = self.it[k]
            kw = 18 if fl & MC.SUB else 24 + MC.width(self.r13, MC.key_text(key, mods)) if key else 0
            w = max(w, tx + MC.width(self.r13, raw) + kw + 12)
        return min(w, W), h

    def rh(self, k):
        return 8 if self.line(k) else 24

    def shown(self, rows, top, r, mh, scr):
        y = (20 if scr else 4) + sum(self.rh(rows[j]) for j in range(top, r))
        return r >= top and y + self.rh(rows[r]) <= mh - (20 if scr else 4), y

    def draw6(self, ref, x, y, w, h, rows, hot, top, scr, sub=-1):
        M, clip = self.M, (x, y, w, h)
        fill(ref, x, y, w, h, M['BG'])
        DC.outline(ref, x, y, w, h, M['LINE'])
        tx = self.tx(rows)
        last = top
        for r, k in enumerate(rows):
            ok, yy = self.shown(rows, top, r, h, scr)
            if not ok:
                continue
            last = r + 1
            yy += y
            if self.line(k):
                fill(ref, x + 8, yy + 4, w - 16, 1, M['SEP'])
                continue
            lit = r == hot
            if lit:
                MC.gradv(ref, x + 3, yy, w - 6, 24, M['ACC_L'], M['ACC'])
            if k == -2:
                mask(ref, self.marks[2], x + 8, yy + 4, WHITE if lit else M['BACK'], clip)
                text(ref, self.b13, x + 28, yy + 17, self.it[sub][5], WHITE if lit else M['TEXT'], clip)
                continue
            lv, fl, iid, key, mods, raw = self.it[k]
            tc = WHITE if lit else M['OFF'] if fl & MC.OFF else M['TEXT']
            if fl & MC.CHECKED:
                mask(ref, self.marks[0], x + 6, yy + 4, tc, clip)
            if self.icons[k]:
                DK.blend(ref, icon(self.icons[k]), x + 8, yy + 4)
            text(ref, self.r13, x + tx, yy + 17, raw, tc, clip)
            if fl & MC.SUB:
                mask(ref, self.marks[1], x + w - 22, yy + 4, tc, clip)
            elif key:
                ks = MC.key_text(key, mods)
                text(ref, self.r13, x + w - 12 - MC.width(self.r13, ks), yy + 17, ks, M['KEY_HOT'] if lit else M['OFF'], clip)
        if scr:
            for j in range(5):
                if top > 0:
                    fill(ref, x + w // 2 - j, y + 9 + j, 2 * j + 1, 1, M['BACK'])
                if last < len(rows):
                    fill(ref, x + w // 2 - j, y + h - 10 - j, 2 * j + 1, 1, M['BACK'])


def main():
    fdir_frames, run, dh, fh, mh, fdir = sys.argv[1:7]
    D, IC = DK.desk_h(dh)
    FD, ficons = DC.frame_h(fh)
    M, marks = MC.menu_h(mh)
    r13, b13 = font(fdir, 'MalvinaSans', 'Regular', 13), font(fdir, 'MalvinaSans', 'Bold', 13)
    b12, r12 = font(fdir, 'MalvinaSans', 'Bold', 12), font(fdir, 'MalvinaSans', 'Regular', 12)
    items, ctx, ic_items, ic_ctx, val, wins, shots = [], [], [], [], {}, [], []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] in ('MENUITEM', 'CTXITEM'):
            raw = b'' if p[6] == '-' else MC.cut63(bytes.fromhex(p[6]))
            (items if p[0] == 'MENUITEM' else ctx).append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), raw))
            (ic_items if p[0] == 'MENUITEM' else ic_ctx).append(int(p[7]))
        elif p[0] in ('DESKCLOCK', 'DESKBAR', 'DESKDOCK'):
            val[p[0]] = p[1:]
        elif p[0] == 'DECOWIN':
            wins.append(p)
        elif p[0] == 'MENUSHOT':
            shots.append(p[1:])
    if len(val) != 3 or not items or not ctx or not wins or len(shots) < 3:
        print('menucheck6: no MENUITEM / CTXITEM / DESK* / DECOWIN / 3 MENUSHOT lines')
        sys.exit(1)
    name = bytes.fromhex(val['DESKBAR'][0])
    titles = []
    x = D['BAR_NAME_X'] + MC.width(b13, name) + 10
    for k, t in enumerate(items):
        if not t[0]:
            w = MC.width(r13, t[5]) + 16
            titles.append((x, w, k))
            x += w
    bad = 0
    for shot in shots:
        ref = np.zeros((H, W, 3), np.int32)
        bar = shot[1] == 'bar'
        open_t = int(shot[2]) if bar else -1

        def draw_titles(r):
            for j, (tx, tw, k) in enumerate(titles):
                on = j == open_t
                if on:
                    fill(r, tx, 0, tw, 23, M['ACC'])
                text(r, r13, tx + 8, 17, items[k][5], WHITE if on else D['BAR_TEXT'], (0, 0, W, H))
        DK.desk(ref, D, IC, (r13, b13, b12, r12), val, draw_titles)
        ns = ref.copy()                 # О15.2: without the focused (layer) window's shadow: the menu's replaces it
        for p in wins:
            DC.window(ref, FD, ficons, b13, p)
            DC.window(ns, FD, ficons, b13, p, shade=p[6] != '1')
        hot, top = int(shot[4]), int(shot[5])
        if bar:
            mn = Menu6(items, ic_items, M, marks, r13, b13)
            rows = mn.rows(titles[open_t][2] + 1, -1)
            mx, my = titles[open_t][0], 23
            room = H - my - 4
        else:
            mn = Menu6(ctx, ic_ctx, M, marks, r13, b13)
            rows = mn.rows(0, -1)
            mx, my = int(shot[2]), int(shot[3])
            room = H
        mw, mhh = mn.size(rows, -1)
        scr = mhh > room
        if scr:
            mhh = room
            if not bar:
                my = 0
        if not bar and my + mhh > H:
            my = my - mhh if my - mhh >= 0 else H - mhh
        mx, my = max(0, min(mx, W - mw)), max(0, min(my, H - mhh))
        DC.shadow(ref, mx, my, mw, mhh, ns)
        mn.draw6(ref, mx, my, mw, mhh, rows, hot, top, scr)
        bad += MC.compare(fdir_frames, shot[0], ref)
    if bad:
        sys.exit(1)
    print('menucheck6: %d frames (a menu with icons scrolled by the wheel, to its end, a context menu taller than the screen) the same as drawn '
          'here by the blitter\'s and the compositor\'s formulas, pixel by pixel' % len(shots))


if __name__ == '__main__':
    main()
