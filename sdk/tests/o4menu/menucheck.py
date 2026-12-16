#!/usr/bin/env python3
"""О4.7 o4menu: the menus' frames the machine drew against the same drawn here: the desktop and the windows
as ../o4desk/deskcheck.py and ../o4deco/decocheck.py draw them, the bar's titles, the menu (FILL, GRADV,
GLYPH, the marks from menu.h) on layer 0 and its hardware shadow on what is under it (docs/HW.md). The
layout (the titles, the rows, the width, the place) is OS-API 50's, computed here again from the items.

  menucheck.py <frames dir> <run output> <desk.h> <frame.h> <menu.h> <fonts dir>

The run prints "MENUITEM level flags id key mods text-hex" (the window's menu), "CTXITEM ..." (the context
menu), "DESK...", "DECOWIN ..." bottom first, then "MENUSHOT name bar title-index sub-item lit-row" or
"MENUSHOT name ctx x y lit-row" before each frame name_000.png."""
import os
import re
import sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'o4font'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4deco'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4desk'))
from mvfdraw import font, text, fill, mask  # noqa: E402
import decocheck as DC  # noqa: E402
import deskcheck as DK  # noqa: E402

W, H = 800, 600
SEP, OFF, CHECKED, SUB = 1, 2, 4, 8
CTRL, SHIFT, ALT, GUI = 2, 1, 4, 8
SH_T = [256, 230, 198, 164, 130, 98, 70, 45, 25, 10]
WHITE = 0xFFFFFFFF


def menu_h(path):
    s = open(path).read()
    d = {m.group(1): int(m.group(2), 0) for m in re.finditer(r'#define MENU_(\w+) (0x[0-9A-Fa-f]+)u', s)}
    vals = [int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]{2})\b', s[s.index('menu_mark'):])]
    assert len(vals) == 3 * 128
    marks = []
    for k in range(3):
        b = np.array(vals[k * 128:(k + 1) * 128], np.int32).reshape(16, 8)
        a = np.zeros((16, 16), np.int32)
        a[:, 0::2] = b >> 4
        a[:, 1::2] = b & 15
        marks.append(a)
    return d, marks


def width(f, raw):
    return text(np.zeros((40, 2000, 3), np.int32), f, 0, 20, raw, WHITE, (0, 0, 2000, 40))


def key_text(key, mods):
    if not key:
        return b''
    s = ''
    for m, n in ((CTRL, 'Ctrl+'), (ALT, 'Alt+'), (SHIFT, 'Shift+'), (GUI, 'Win+')):
        if mods & m:
            s += n
    names = {0x28: 'Enter', 0x29: 'Esc', 0x2A: 'BkSp', 0x2B: 'Tab', 0x2C: 'Space', 0x4C: 'Del'}
    if 0x04 <= key <= 0x1D:
        s += chr(ord('A') + key - 4)
    elif 0x1E <= key <= 0x27:
        s += '0' if key == 0x27 else chr(ord('1') + key - 0x1E)
    elif 0x3A <= key <= 0x45:
        s += 'F%d' % (key - 0x39)
    else:
        s += names.get(key, '')
    return s.encode()


def cut63(raw):   # OS-API 61 р: a menu item up to 63 bytes (was 31)
    if len(raw) <= 63:
        return raw
    n = 63
    while n and (raw[n] & 0xC0) == 0x80:
        n -= 1
    return raw[:n]


def gradv(ref, x, y, w, h, c1, c2):
    DK.gradv(ref, x, y, w, h, c1, c2)


def shadow(ref, x, y, w, h):
    """the hardware shadow of an opaque layer (x, y, w, h) on what is under it"""
    x0, x1, y0, y1 = x + 8, x + 4 + w - 1 - 4, y + 10, y + 6 + h - 1 - 4
    for py in range(max(0, y + 1), min(H, y + h + 11)):
        for px in range(max(0, x - 1), min(W, x + w + 9)):
            if x <= px < x + w and y <= py < y + h:
                continue
            dx = x0 - px if px < x0 else px - x1 if px > x1 else 0
            dy = y0 - py if py < y0 else py - y1 if py > y1 else 0
            if dx >= 10 or dy >= 10:
                continue
            k = (((SH_T[dy] * 102) >> 8) * 256) >> 8
            st = (SH_T[dx] * k) >> 8
            r5, g6, b5 = ref[py, px]
            c8 = [(r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)]
            c8 = [c - ((c * st) >> 8) for c in c8]
            ref[py, px] = [c8[0] >> 3, c8[1] >> 2, c8[2] >> 3]


class Menu:
    """OS-API 50's menu as wm builds it (rows, size, place) and draws it"""

    def __init__(self, items, M, marks, r13, b13):
        self.it, self.M, self.marks, self.r13, self.b13 = items, M, marks, r13, b13

    def rows(self, start, sub):
        it = self.it
        if sub >= 0:
            r, lv = [-2, -3], it[sub][0]      # the next level, up to an item of its own (Б1.9: the sign's menu has 3)
            k = sub + 1
            while k < len(it) and it[k][0] > lv:
                if it[k][0] == lv + 1:
                    r.append(k)
                k += 1
            return r
        r, k = [], start
        while k < len(it) and it[k][0]:
            if it[k][0] == 1:
                r.append(k)
            k += 1
        return r

    def line(self, k):
        return k == -3 or (k >= 0 and self.it[k][1] & SEP)

    def size(self, rows, sub):
        w, h = 160, 8
        for k in rows:
            h += 8 if self.line(k) else 24
            if self.line(k):
                continue
            tw = width(self.b13, self.it[sub][5]) if k == -2 else width(self.r13, self.it[k][5])
            kw = 0
            if k >= 0 and self.it[k][1] & SUB:
                kw = 30 - 12
            elif k >= 0 and self.it[k][3]:
                kw = 24 + width(self.r13, key_text(self.it[k][3], self.it[k][4]))
            w = max(w, 28 + tw + kw + 12)
        return min(w, W), h

    def draw(self, ref, x, y, w, h, rows, sub, hot):
        M, clip = self.M, (x, y, w, h)
        fill(ref, x, y, w, h, M['BG'])
        DC.outline(ref, x, y, w, h, M['LINE'])
        yy = y + 4
        for r, k in enumerate(rows):
            if self.line(k):
                fill(ref, x + 8, yy + 4, w - 16, 1, M['SEP'])
                yy += 8
                continue
            lit = r == hot
            if lit:
                gradv(ref, x + 3, yy, w - 6, 24, M['ACC_L'], M['ACC'])
            if k == -2:
                mask(ref, self.marks[2], x + 8, yy + 4, WHITE if lit else M['BACK'], clip)
                text(ref, self.b13, x + 28, yy + 17, self.it[sub][5], WHITE if lit else M['TEXT'], clip)
            else:
                lv, fl, iid, key, mods, raw = self.it[k]
                tc = WHITE if lit else M['OFF'] if fl & OFF else M['TEXT']
                if fl & CHECKED:
                    mask(ref, self.marks[0], x + 6, yy + 4, tc, clip)
                text(ref, self.r13, x + 28, yy + 17, raw, tc, clip)
                if fl & SUB:
                    mask(ref, self.marks[1], x + w - 22, yy + 4, tc, clip)
                elif key:
                    ks = key_text(key, mods)
                    text(ref, self.r13, x + w - 12 - width(self.r13, ks), yy + 17, ks, M['KEY_HOT'] if lit else M['OFF'], clip)
            yy += 24


def compare(fdir, name, ref):
    png = os.path.join(fdir, name + '_000.png')
    if not os.path.exists(png):
        print('menucheck: no frame', png)
        return 1
    im = np.asarray(Image.open(png).convert('RGB')).astype(np.int32)[:H, :W]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
    diff = np.any(got != ref, axis=2)
    nd = int(diff.sum())
    if not nd:
        return 0
    ys, xs = np.nonzero(diff)
    print('menucheck: %s: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d, columns %d..%d'
          % (name, nd, xs[0], ys[0], tuple(got[ys[0], xs[0]]), tuple(ref[ys[0], xs[0]]), ys.min(), ys.max(), xs.min(), xs.max()))
    Image.fromarray((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(fdir, name + '_ref.png'))
    return 1


def main():
    fdir_frames, run, dh, fh, mh, fdir = sys.argv[1:7]
    D, IC = DK.desk_h(dh)
    FD, ficons = DC.frame_h(fh)
    M, marks = menu_h(mh)
    r13, b13 = font(fdir, 'MalvinaSans', 'Regular', 13), font(fdir, 'MalvinaSans', 'Bold', 13)
    b12, r12 = font(fdir, 'MalvinaSans', 'Bold', 12), font(fdir, 'MalvinaSans', 'Regular', 12)
    lines = open(run, encoding='utf-8', errors='replace').read().split('\n')
    items, ctx, val, wins, shots = [], [], {}, [], []
    for ln in lines:
        p = ln.split()
        if not p:
            continue
        if p[0] in ('MENUITEM', 'CTXITEM'):
            raw = b'' if p[6] == '-' else cut63(bytes.fromhex(p[6]))
            (items if p[0] == 'MENUITEM' else ctx).append((int(p[1]), int(p[2]), int(p[3]), int(p[4]), int(p[5]), raw))
        elif p[0] in ('DESKCLOCK', 'DESKBAR', 'DESKDOCK'):
            val[p[0]] = p[1:]
        elif p[0] == 'DECOWIN':
            wins.append(p)
        elif p[0] == 'MENUSHOT':
            shots.append(p[1:])
    if len(val) != 3 or not items or not ctx or not wins or len(shots) < 5:
        print('menucheck: no MENUITEM / CTXITEM / DESK* / DECOWIN / 5 MENUSHOT lines')
        sys.exit(1)
    name = bytes.fromhex(val['DESKBAR'][0])
    titles = []                     # (x, w, item)
    x = D['BAR_NAME_X'] + width(b13, name) + 10
    for k, t in enumerate(items):
        if t[0]:
            continue
        w = width(r13, t[5]) + 16
        if x + w > W - 96 or len(titles) == 8:
            break
        titles.append((x, w, k))
        x += w
    bad = 0
    for shot in shots:
        ref = np.zeros((H, W, 3), np.int32)
        bar = shot[1] == 'bar'
        if shot[1] == 'tip':        # the Dock's tooltip: no menu open
            DK.desk(ref, D, IC, (r13, b13, b12, r12), val, lambda r: [text(r, r13, tx + 8, 17, items[k][5], D['BAR_TEXT'], (0, 0, W, H)) for tx, tw, k in titles])
            for p in wins:
                DC.window(ref, FD, ficons, b13, p)
            napps = int(val['DESKDOCK'][0])
            x0 = (W - (8 + 32 * (napps + 1) + 8 + 8)) // 2
            c = x0 + 8 + 32 * int(shot[2]) + 16
            raw = bytes.fromhex(shot[3])
            tw = width(r12, raw)
            tx, ty, w = max(0, min(c - tw // 2 - 6, W - tw - 12)), 564 - 26, tw + 12
            fill(ref, tx, ty, w, 20, M['TIP'])
            for rx, ry, rw, rh in ((1, 0, w - 2, 1), (1, 19, w - 2, 1), (0, 1, 1, 18), (w - 1, 1, 1, 18)):
                fill(ref, tx + rx, ty + ry, rw, rh, M['LINE'])
            text(ref, r12, tx + 6, ty + 14, raw, M['TIP_TEXT'], (tx, ty, w, 20))
            bad += compare(fdir_frames, shot[0], ref)
            continue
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
        if bar:
            mn, sub, hot = Menu(items, M, marks, r13, b13), int(shot[3]), int(shot[4])
            rows = mn.rows(titles[open_t][2] + 1, sub)
            mw, mhh = mn.size(rows, sub)
            mx, my = titles[open_t][0], 23
        else:
            mn, sub, hot = Menu(ctx, M, marks, r13, b13), -1, int(shot[4])
            rows = mn.rows(0, -1)
            mw, mhh = mn.size(rows, -1)
            mx, my = int(shot[2]), int(shot[3])
            if my + mhh > H:
                my = my - mhh if my - mhh >= 0 else H - mhh
        mx, my = max(0, min(mx, W - mw)), max(0, min(my, H - mhh))
        DC.shadow(ref, mx, my, mw, mhh, ns)
        mn.draw(ref, mx, my, mw, mhh, rows, sub, hot)
        bad += compare(fdir_frames, shot[0], ref)
    if bad:
        sys.exit(1)
    print('menucheck: %d frames (the bar\'s menus, a submenu, a context menu, the Dock\'s tooltip) the same as drawn here by the blitter\'s and '
          'the compositor\'s formulas from desk.h, frame.h, menu.h and the font files, pixel by pixel' % len(shots))


if __name__ == '__main__':
    main()
