#!/usr/bin/env python3
"""О6.1 o6apps: the window "Программы" (Apps.mvx; sketch o6-launch.png B, OS-API 61 MV_UI_GRID) against the same
drawn here: the page, the grid on it without a field (MV_UI_PLAIN) - cells 106 x 96 (48) / 88 x 76 (32), as
many columns as fit left of the scroll bar (there when the rows do not fit), in the middle, from 16 below the
top; the selected one a rectangle 4 narrower than its cell (GRID_SEL, an ACC_L frame), the icon in the middle
of the cell (BLEND; 48 from the program's MVX2 file, the common desk_win48 when it has none; 32: each 3 x 3
into 2 x 2, weights 2:1 / 1:2, by reciprocals as Apps.mvx: the taps of one alpha by their colours alone), the name under it centred, cut with "…" (13 px / 12 px font); a line at 260,
the hint at 16, 287 in OFF.

  appscheck.py <frames dir> <run output> <look.h> <desk.h> <fonts dir> <programs dir>

The run prints "APPSHOT name x y size value top n" (the content on the screen, the first n programs by name) before
each frame name_000.png."""
import os
import struct
import sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'l10n'))
import rucat as RC  # noqa: E402
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4ui', 'o4font', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import uicheck as UC  # noqa: E402
from mvfdraw import font  # noqa: E402
import deskcheck as DK  # noqa: E402

CW, CH = 454, 304
GRID_H = CH - 44 - 2
SB = 16
ELL = '…'.encode()


def program(path):
    """(name, 48 x 48 icon or None) of an MVX2 program, None if not one"""
    b = open(path, 'rb').read()
    if len(b) < 64:
        return None
    magic, ver, flags, hs, img, bss, stk, ent, rel, imp, req, strs = struct.unpack('>IHHIIIIIIIII', b[:44])
    if magic != 0x4D565832 or hs < 64 or flags & 1:
        return None
    off = hs + img + 4 * rel + 8 * imp + 4 * req
    name = b[off:off + min(strs, 63)].split(b'\0')[0]
    if len(name) > 31:                  # at a whole character, as mvx2_info
        n = 31
        while n and (name[n] & 0xC0) == 0x80:
            n -= 1
        name = name[:n]
    if not name:
        name = os.path.basename(path)[:-4].encode()
    name = RC.local_name(path, name)    # О6.3: the image's ru catalogs (tests/l10n/add_ru.sh)
    ic = struct.unpack('>I', b[56:60])[0]
    big = np.array(struct.unpack('>2304H', b[ic:ic + 4608]), np.int32).reshape(48, 48) if ic else None
    if big is not None and not big.any():
        big = None
    return name, big


REC = [0] + [(32768 + k // 2) // k for k in range(1, 136)]


def third(s):
    """48 -> 32 as Apps.mvx: each 3 x 3 into 2 x 2, weights 2:1 / 1:2 each way; the taps of one alpha: that alpha, a
    colour sum * REC[9] >> 15; else alpha sum * REC[9] >> 15, a colour by alpha: sum * REC[alpha sum] >> 15 (rounded)"""
    wt = ((2, 1, 0), (0, 1, 2))
    ic = np.zeros((32, 32), np.int32)
    for y in range(32):
        for x in range(32):
            taps = [(wt[y & 1][j] * wt[x & 1][i], int(s[y // 2 * 3 + j, x // 2 * 3 + i])) for j in range(3) for i in range(3)]
            taps = [t for t in taps if t[0]]
            al = {p >> 12 for w, p in taps}
            if len(al) == 1:
                a = al.pop()
                if a:
                    c = [sum(w * (p >> sh & 15) for w, p in taps) for sh in (8, 4, 0)]
                    ic[y, x] = a << 12 | (c[0] * REC[9] + 16384) >> 15 << 8 | (c[1] * REC[9] + 16384) >> 15 << 4 | (c[2] * REC[9] + 16384) >> 15
                continue
            sa = sum(w * (p >> 12) for w, p in taps)
            sc = [sum(w * (p >> 12) * (p >> sh & 15) for w, p in taps) for sh in (8, 4, 0)]
            r = REC[sa]
            ic[y, x] = (sa * REC[9] + 16384) >> 15 << 12 | (sc[0] * r + 16384) >> 15 << 8 | (sc[1] * r + 16384) >> 15 << 4 | (sc[2] * r + 16384) >> 15
    return ic


def blend(S, ic, x, y):
    """BLEND of an ARGB4444 icon in the surface's clip"""
    cx, cy, cw, ch = S.clip
    n = ic.shape[0]
    x0, y0, x1, y1 = max(x, cx), max(y, cy), min(x + n, cx + cw), min(y + n, cy + ch)
    if x1 <= x0 or y1 <= y0:
        return
    part = np.zeros((y1 - y0, x1 - x0, 3), np.int32)
    part[:] = S.a[y0:y1, x0:x1]
    sub = ic[y0 - y:y1 - y, x0 - x:x1 - x]
    pad = np.zeros((max(sub.shape), max(sub.shape)), np.int32)
    pad[:sub.shape[0], :sub.shape[1]] = sub
    tmp = np.zeros((pad.shape[0], pad.shape[1], 3), np.int32)
    tmp[:part.shape[0], :part.shape[1]] = part
    DK.blend(tmp, pad, 0, 0)
    S.a[y0:y1, x0:x1] = tmp[:part.shape[0], :part.shape[1]]


def cut_text(S, f, cx, y, raw, maxw, c):
    tw, ew = UC.width(f, raw), 0
    if tw > maxw:
        ew = UC.width(f, ELL)
        while raw and tw + ew > maxw:
            raw = raw.decode()[:-1].encode()
            tw = UC.width(f, raw)
    x = cx - (tw + ew) // 2
    S.text(f, x, y, raw, c)
    if ew:
        S.text(f, x + tw, y, ELL, c)


def vbar(S, C, MK, x, y, h, value, mx, pg):
    """o4-scroll.png B, vertical, nothing under the pointer"""
    S.rect(x, y, SB, h, C['TRACK'])
    S.mark(MK['ar_up'], x, y, C['ARROW'])
    S.mark(MK['ar_down'], x, y + h - SB, C['ARROW'])
    S.rect(x, y, 1, h, C['TRACK_EDGE'])
    pos, sz = UC.bar_thumb(h, value, mx, pg)
    if sz:
        S.grad(x + 4, y + SB + 2 + pos, 9, sz, C['THUMB_TOP'], C['THUMB_BOT'])


def draw(C, MK, r13, r12, progs, size, value, top):
    S = UC.Surf(CW, CH)
    S.rect(0, 0, CW, CH, C['PAGE'])
    big = size == 48
    cw, ch, sel, iy, ty, tw = (106, 96, 88, 10, 76, 98) if big else (88, 76, 72, 6, 56, 80)
    oy = 16
    vis = max((GRID_H - oy - sel) // ch + 1, 1)
    for bar in (0, 1):
        room = CW - (SB if bar else 0)
        cols = max(room // cw, 1)
        nr = (len(progs) + cols - 1) // cols
        if nr <= vis:
            break
    bar = nr > vis
    ox = (room - cols * cw) // 2
    S.set_clip((0, 0, CW - (SB if bar else 0), GRID_H))
    f = r13 if big else r12
    for r in range(vis + 1):
        for c in range(cols):
            k = (top + r) * cols + c
            if k >= len(progs):
                break
            xx, yy = ox + cw * c, oy + ch * r
            if k == value:
                S.rect(xx + 2, yy, cw - 4, sel, C['GRID_SEL'])
                S.frame(xx + 2, yy, cw - 4, sel, C['ACC_L'], 0)
            name, ic = progs[k]
            blend(S, ic if big else third(ic), xx + (cw - size) // 2, yy + iy)
            cut_text(S, f, xx + cw // 2, yy + ty, name, tw, C['TEXT'])
    S.set_clip(None)
    if bar:
        vbar(S, C, MK, CW - SB, 0, GRID_H, top, nr - vis, vis)
    S.rect(0, CH - 44, CW, 1, 0xFFD6DAE0)
    S.text(r13, 16, CH - 17, 'Двойной щелчок или Enter — запуск'.encode(), C['OFF'])
    return S


def main():
    fdir_frames, run, lh, dh, fdir, pdir = sys.argv[1:7]
    C, MK = UC.look_h(lh)
    D, IC = DK.desk_h(dh)
    r13, r12 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Regular', 12)
    progs = []
    for fn in sorted(os.listdir(pdir)):
        if fn.lower().endswith('.mvx'):
            p = program(os.path.join(pdir, fn))
            if p:
                progs.append((p[0], p[1] if p[1] is not None else IC['win48']))
    progs.sort(key=lambda p: p[0])
    shots = [ln.split()[1:] for ln in open(run, encoding='utf-8', errors='replace').read().split('\n') if ln.startswith('APPSHOT ')]
    if len(shots) < 5 or len(progs) < 10:
        print('appscheck: %d APPSHOT lines, %d programs' % (len(shots), len(progs)))
        sys.exit(1)
    bad = 0
    for name, x, y, size, value, top, n in shots:
        S = draw(C, MK, r13, r12, progs[:int(n)], int(size), int(value), int(top))
        bad += UC.compare(fdir_frames, name, int(x), int(y), S, 'apps')
    if bad:
        sys.exit(1)
    print('appscheck: %d frames of the window "Программы" (%d programs; 48 at the top, scrolled, 32, 48 again; 4 programs: no scroll bar) the same as drawn '
          'here, pixel by pixel' % (len(shots), len(progs)))


if __name__ == '__main__':
    main()
