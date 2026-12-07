#!/usr/bin/env python3
"""О6.2 o6ui: the window with the ui's new elements (OS-API 61; sketch o6-files.png A) against the same drawn here
from the library's state (the UIEL / UIX / UIR / UIC / UISET lines of __mv_ui_dump), look.h and the fonts:

- the side list (SIDE): its colour, a line at its right; from 4: a heading 24 (bold 11 at 10, 14), a row with a
  sub line 40 (bold 13 at 16, the sub regular 11 at 31), else 24 (36 with icons 24); the chosen row ACC (window
  active, else LIST_GREY) 4 in, 2 shorter; the icon at 10 + (24 - side) / 2, in the middle; the text from 20 + side;
- the table (TABLE): white, the header 22 (HEAD_TOP -> BT_BOT, its line), the titles at 8, 16 (the sorted one bold,
  its mark 12 at 14 after it), lines between the titles; rows of 20 from 23, the selected ACC (focus) / LIST_GREY;
  the icon at 6; the first column's text at 28 (8 without icons), the others at 8 / at the right 8 in, CELL; cut
  with "…"; no rows: the hint at 80 in the middle; the frame; the scroll bar as a list's;
- the grid (GRID) in its field: white, the frame, the cells' columns in the middle, from 6;
- the progress bar (PROGRESS): white, the frame, ACC_L -> ACC from 2 over (w - 4) * value / max.

  o6uicheck.py <frames dir> <run output> <look.h> <fonts dir>"""
import os
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4ui', 'o4font', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import uicheck as UC  # noqa: E402
from mvfdraw import font  # noqa: E402
import deskcheck as DK  # noqa: E402

TABLE, GRID, SIDE, NUMBER, PROGRESS = 10, 11, 12, 13, 14
NB_W = 16                 # a number field's ▲▼ column
MULTI = 0x0200                          # OS-API 61 с
HEAD, ROWOFF = 1, 2
C_RIGHT, C_UP, C_DOWN = 1, 2, 4
ROW, SB, THEAD = 20, 16, 23
ELL = '…'.encode()


def icon(n, k):
    ic = np.zeros((n, n), np.int32)
    for j in range(n):
        for i in range(n):
            a = 15 if 2 <= i < n - 2 and 2 <= j < n - 2 else 7 if 1 <= i < n - 1 and 1 <= j < n - 1 else 0
            ic[j, i] = a << 12 | (k * 5 + 3) % 16 << 8 | (i + k) % 16 << 4 | (j * 2 + k) % 16
    return ic


def blend(S, ic, x, y):
    cx, cy, cw, ch = S.clip
    n = ic.shape[0]
    x0, y0, x1, y1 = max(x, cx), max(y, cy), min(x + n, cx + cw), min(y + n, cy + ch)
    if x1 <= x0 or y1 <= y0:
        return
    pad = np.zeros((n, n), np.int32)
    sub = ic[y0 - y:y1 - y, x0 - x:x1 - x]
    pad[:sub.shape[0], :sub.shape[1]] = sub
    tmp = np.zeros((n, n, 3), np.int32)
    tmp[:y1 - y0, :x1 - x0] = S.a[y0:y1, x0:x1]
    DK.blend(tmp, pad, 0, 0)
    S.a[y0:y1, x0:x1] = tmp[:y1 - y0, :x1 - x0]


def cell(S, f, x, y, raw, maxw, align, c):
    tw, ew = UC.width(f, raw), 0
    if tw > maxw:
        ew = UC.width(f, ELL)
        while raw and tw + ew > maxw:
            raw = raw.decode()[:-1].encode()
            tw = UC.width(f, raw)
    if align == 1:
        x -= tw + ew
    elif align == 2:
        x -= (tw + ew) // 2
    S.text(f, x, y, raw, c)
    if ew:
        S.text(f, x + tw, y, ELL, c)


def vbar(S, C, MK, x, y, h, value, mx, pg):
    S.rect(x, y, SB, h, C['TRACK'])
    S.mark(MK['ar_up'], x, y, C['ARROW'])
    S.mark(MK['ar_down'], x, y + h - SB, C['ARROW'])
    S.rect(x, y, 1, h, C['TRACK_EDGE'])
    pos, sz = UC.bar_thumb(h, value, mx, pg)
    if sz:
        S.grad(x + 4, y + SB + 2 + pos, 9, sz, C['THUMB_TOP'], C['THUMB_BOT'])


def columns(cols, width):
    if not cols:
        return [0, width]
    fixed = sum(c[0] for c in cols)
    zeros = sum(1 for c in cols if not c[0])
    rest, seen, x = width - fixed, 0, [0]
    for w, fl, t in cols:
        if not w:
            seen += 1
            w = (rest - rest // zeros * (zeros - 1) if seen == zeros else rest // zeros) if rest > 0 else 0
        x.append(x[-1] + w)
    return x


def dots(S, x, y, w, h, c):
    """the cursor row of a multi-selection (OS-API 61 с): a dot every 2 px"""
    for i in range(0, w, 2):
        S.rect(x + i, y, 1, 1, c)
        S.rect(x + i, y + h - 1, 1, 1, c)
    for i in range(2, h - 1, 2):
        S.rect(x, y + i, 1, 1, c)
        S.rect(x + w - 1, y + i, 1, 1, c)


def marks(e, ext):
    """(is row r selected, does row r get the dotted cursor): MV_UI_MULTI's set from UIMK, else the value's row"""
    mk = ext[e.i].get('mk') if e.flags & MULTI else None
    if mk is None:
        return (lambda r: r == e.value), (lambda r: False)
    return (lambda r: r in mk), (lambda r: r == e.value and not (len(mk) == 1 and r in mk))


def draw(C, MK, F, els, ext, focus, active, ww, wh):
    S = UC.Surf(ww, wh)
    S.rect(0, 0, ww, wh, C['PAGE'])
    UC.draw(S, C, MK, F['r13'], F['b13'], els, focus, active, -1, ww, wh)   # the buttons (◀ ▲ ▼, OS-API 61 л)
    draw_into(S, C, MK, F, els, ext, focus, active)
    return S


def number(S, C, MK, F, e, foc):
    off = e.flags & 0x10
    x, y, w, h = e.x, e.y, e.w, e.h
    S.set_clip(None)
    S.rect(x, y, w, h, C['OFF_BG'] if off else C['FIELD'])
    S.frame(x, y, w, h, C['ACC'] if foc else C['OFF_LINE'] if off else C['LINE'], 0)
    if foc:
        S.frame(x - 1, y - 1, w + 2, h + 2, C['HALO'], 1)
    bx, hh = x + w - NB_W, (h - 2) // 2
    S.rect(bx, y + 1, NB_W - 1, h - 2, C['TRACK'])
    S.rect(bx, y + 1, 1, h - 2, C['TRACK_EDGE'])
    for p, m in ((1, 'ar_up'), (2, 'ar_down')):
        py = y + 1 if p == 1 else y + 1 + hh
        S.set_clip((bx + 1, py, NB_W - 2, hh))
        S.mark(MK[m], bx, py + hh // 2 - 8, C['OFF'] if off else C['ARROW'])
    S.set_clip((x + 1, y + 1, w - 2 - NB_W, h - 2))
    tx = x + 6
    a0, a1 = min(e.cur, e.anchor), max(e.cur, e.anchor)
    if foc and a1 > a0:
        x0, x1 = tx + UC.width(F['r13'], e.text[:a0]), tx + UC.width(F['r13'], e.text[:a1])
        S.rect(x0, y + 4, x1 - x0, 16, C['SEL'])
    S.text(F['r13'], tx, y + 17, e.text, C['OFF'] if off else C['TEXT'])
    if foc and a1 == a0:
        S.rect(tx + UC.width(F['r13'], e.text[:e.cur]) + 1, y + 5, 1, 15, C['TEXT'])
    S.set_clip(None)


def draw_into(S, C, MK, F, els, ext, focus, active, icon=icon):
    """the elements of kinds TABLE .. PROGRESS of els (others skipped) into S; icon(side, k): the k-th icon"""
    for e in els:
        if e.kind == NUMBER and e.shown:     # OS-API 61, О6.3: a field and ▲▼ on its right
            number(S, C, MK, F, e, active and focus == e.i)
            continue
        if e.kind not in (TABLE, GRID, SIDE, PROGRESS) or not e.shown:
            continue
        x, y, w, h = e.x, e.y, e.w, e.h
        isz, cols, rows = ext[e.i]['isz'], ext[e.i]['cols'], ext[e.i]['rows']
        foc = active and focus == e.i
        is_on, has_dots = marks(e, ext)
        S.set_clip((x - 2, y - 2, w + 4, h + 4))
        if e.kind == TABLE:
            n = len(rows)
            vis = (h - THEAD - 1) // ROW
            bar = n > vis
            rw = w - 2 - (SB if bar else 0)
            cx = columns(cols, rw)
            x0, r0 = x + 1, y + THEAD
            S.rect(x, y, w, h, C['FIELD'])
            S.grad(x0, y + 1, w - 2, 21, C['HEAD_TOP'], C['BT_BOT'])
            S.rect(x0, y + 22, w - 2, 1, C['LINE'])
            S.set_clip((x0, y + 1, w - 2, 21))
            for k, (cw, fl, t) in enumerate(cols):
                srt = fl & (C_UP | C_DOWN)
                f = F['b13'] if srt else F['r13']
                if k:
                    S.rect(x0 + cx[k], y + 4, 1, 16, C['OFF_LINE'])
                S.text(f, x0 + cx[k] + 8, y + 16, t, C['HEAD_TEXT'])
                if srt:
                    S.mark(MK['sort_down' if fl & C_DOWN else 'sort_up'], x0 + cx[k] + 14 + UC.width(f, t), y + 6, C['HEAD_TEXT'])
            S.set_clip((x0, r0, rw, y + h - 1 - r0))
            for k in range(vis + 1):
                r = e.top + k
                if r >= n:
                    break
                yy = r0 + ROW * k
                text, ic, fl, sub = rows[r]
                lit = is_on(r)
                if lit:
                    S.rect(x0, yy, rw, ROW, C['ACC'] if foc else C['LIST_GREY'])
                if foc and has_dots(r):
                    dots(S, x0 + 1, yy + 1, rw - 2, ROW - 2, C['WHITE'] if lit else C['ACC'])
                if ic >= 0 and isz:
                    blend(S, icon(isz, ic), x + 6, yy + (ROW - isz) // 2)
                for c, part in enumerate(text.split(b'\t')[:len(cx) - 1]):
                    tc = C['WHITE'] if lit and foc else C['OFF'] if fl & ROWOFF else C['CELL'] if c else C['TEXT']
                    right = c < len(cols) and cols[c][1] & C_RIGHT
                    lx = x0 + cx[c] + 8 if c else x + (28 if isz else 8)
                    rx = x0 + cx[c + 1] - 8
                    cell(S, F['r13'], rx if right else lx, yy + 15, part, rx - lx, 1 if right else 0, tc)
            if not n and e.hint:
                S.text(F['r13'], x + (w - UC.width(F['r13'], e.hint)) // 2, y + 80, e.hint, C['OFF'])
            S.set_clip((x - 2, y - 2, w + 4, h + 4))
            S.frame(x, y, w, h, C['LINE'], 0)
            if bar:
                vbar(S, C, MK, x + w - 1 - SB, r0, y + h - 1 - r0, e.top, n - vis, vis)
        elif e.kind == SIDE:
            S.rect(x, y, w, h, C['SIDE'])
            S.rect(x + w - 1, y, 1, h, C['TRACK_EDGE'])
            S.set_clip((x, y, w - 1, h))
            yy, si = y + 4, isz or 16
            tx = x + 20 + si
            for k, (text, ic, fl, sub) in enumerate(rows):
                if yy >= y + h:
                    break
                rh = 24 if fl & HEAD else 40 if sub else 36 if isz > 16 else 24
                if fl & HEAD:
                    S.text(F['b11'], x + 10, yy + 14, text, C['SIDE_HEAD'])
                    yy += rh
                    continue
                lit = k == e.value
                on = lit and active
                if lit:
                    S.rect(x + 4, yy, w - 9, rh - 2, C['ACC'] if active else C['LIST_GREY'])
                if ic >= 0 and isz:
                    blend(S, icon(si, ic), x + 10 + (24 - si) // 2, yy + (rh - 2 - si) // 2)
                tc = C['WHITE'] if on else C['OFF'] if fl & ROWOFF else C['TEXT']
                room = x + w - 8 - tx
                if sub:
                    cell(S, F['b13'], tx, yy + 16, text, room, 0, tc)
                    cell(S, F['r11'], tx, yy + 31, sub, room, 0, C['SIDE_SUB_SEL'] if on else C['OFF'])
                else:
                    cell(S, F['r13'], tx, yy + (rh - 2) // 2 + 5, text, room, 0, tc)
                yy += rh
        elif e.kind == PROGRESS:
            S.rect(x, y, w, h, C['FIELD'])
            S.frame(x, y, w, h, C['LINE'], 0)
            if e.max > 0:
                S.grad(x + 2, y + 2, (w - 4) * e.value // e.max, h - 4, C['ACC_L'], C['ACC'])
        elif e.kind == GRID:
            big = not isz or isz >= 48
            cw, ch, sel, iy, ty, tw = (106, 96, 88, 10, 76, 98) if big else (88, 76, 72, 6, 56, 80)
            n = len(rows)
            oy = y + 6
            vis = max((y + h - 1 - oy - sel) // ch + 1, 1)
            for b in (0, 1):
                room = w - 2 - (SB if b else 0)
                ncol = max(room // cw, 1)
                nr = (n + ncol - 1) // ncol
                if nr <= vis:
                    break
            bar = nr > vis
            ox = x + 1 + (room - ncol * cw) // 2
            S.rect(x, y, w, h, C['FIELD'])
            S.frame(x, y, w, h, C['LINE'], 0)
            S.set_clip((x + 1, y + 1, w - 2 - (SB if bar else 0), h - 2))
            f = F['r13'] if big else F['r12']
            for r in range(vis + 1):
                for c in range(ncol):
                    k = (e.top + r) * ncol + c
                    if k >= n:
                        break
                    xx, yy = ox + cw * c, oy + ch * r
                    if is_on(k):
                        S.rect(xx + 2, yy, cw - 4, sel, C['GRID_SEL'] if foc else C['LIST_GREY'])
                        if foc:
                            S.frame(xx + 2, yy, cw - 4, sel, C['ACC_L'], 0)
                    if foc and has_dots(k):
                        dots(S, xx + 4, yy + 2, cw - 8, sel - 4, C['ACC'])
                    text, ic, fl, sub = rows[k]
                    if ic >= 0 and isz:
                        blend(S, icon(isz, ic), xx + (cw - isz) // 2, yy + iy)
                    cell(S, f, xx + cw // 2, yy + ty, text, tw, 2, C['OFF'] if fl & ROWOFF else C['TEXT'])
            S.set_clip((x - 2, y - 2, w + 4, h + 4))
            if bar:
                vbar(S, C, MK, x + w - SB - 1, y + 1, h - 2, e.top, nr - vis, vis)
    S.set_clip(None)


def main():
    fdir_frames, run, lh, fdir = sys.argv[1:5]
    C, MK = UC.look_h(lh)
    F = {'r13': font(fdir, 'LiberationSans', 'Regular', 13), 'b13': font(fdir, 'LiberationSans', 'Bold', 13),
         'r12': font(fdir, 'LiberationSans', 'Regular', 12), 'r11': font(fdir, 'LiberationSans', 'Regular', 11),
         'b11': font(fdir, 'LiberationSans', 'Bold', 11)}
    shots, cur = [], None
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'UISHOT':
            cur = {'name': p[1], 'at': tuple(map(int, p[2:6])), 'els': [], 'ext': {}}
        elif cur is None:
            continue
        elif p[0] == 'UIEL':
            cur['els'].append(UC.El(p))
        elif p[0] == 'UIX':
            cur['ext'][int(p[1])] = {'isz': int(p[2]), 'cols': [], 'rows': []}
        elif p[0] == 'UIR':
            h = lambda v: b'' if v == '-' else bytes.fromhex(v)
            cur['ext'][int(p[1])]['rows'].append((h(p[5]), int(p[3]), int(p[4]), h(p[6])))
        elif p[0] == 'UIMK':
            cur['ext'][int(p[1])].setdefault('mk', set()).update(int(v) for v in p[2:])
        elif p[0] == 'UIC':
            cur['ext'][int(p[1])]['cols'].append((int(p[3]), int(p[4]), b'' if p[5] == '-' else bytes.fromhex(p[5])))
        elif p[0] == 'UISET':
            cur['focus'], cur['active'] = int(p[1]), int(p[2])
        elif p[0] == 'UITIP':
            cur['tip'] = (int(p[1]), int(p[2]), int(p[3]), b'' if p[4] == '-' else bytes.fromhex(p[4]))
        elif p[0] == 'EMU' and p[1:3] == ['SHOTS', '1']:
            shots.append(cur)
            cur = None
    if len(shots) < 5:
        print('o6uicheck: %d shots' % len(shots))
        sys.exit(1)
    bad = tips = 0
    for sh in shots:                    # a number field not in focus: its value with zeros to max's digits
        for e in sh['els']:
            want = (('-' if e.value < 0 else '') + str(abs(e.value)).zfill(len(str(e.max)))).encode()   # (the test's: max has the most digits)
            if e.kind == NUMBER and e.i != sh['focus'] and e.text != want:
                print('o6uicheck: %s: number field %d shows %r, want %r' % (sh['name'], e.i, e.text, want))
                bad += 1
            if e.kind == NUMBER and len(e.text.lstrip(b'-')) > len(str(e.max)):   # typed: no more than max's digits
                print('o6uicheck: %s: number field %d typed %r: more digits than %d' % (sh['name'], e.i, e.text, e.max))
                bad += 1
        x, y, w, h = sh['at']
        S = draw(C, MK, F, sh['els'], sh['ext'], sh['focus'], sh['active'], w, h)
        if 'tip' in sh:                 # the tooltip over it, as the Dock's: 20 high, the text 12 px at 6, 14
            tx, ty, tw, t = sh['tip']
            tx, ty = tx - x, ty - y
            S.rect(tx, ty, tw, 20, C['TIP'])
            for r in ((tx + 1, ty, tw - 2, 1), (tx + 1, ty + 19, tw - 2, 1), (tx, ty + 1, 1, 18), (tx + tw - 1, ty + 1, 1, 18)):
                S.rect(*r, C['TIP_LINE'])
            S.text(F['r12'], tx + 6, ty + 14, t, C['TIP_TEXT'])
            tips += 1
        bad += UC.compare(fdir_frames, sh['name'], x, y, S, 'o6ui')
    if bad:
        sys.exit(1)
    print('o6uicheck: %d frames (a side list, a table sorted and scrolled, a grid in its field, a progress bar; focus moved; '
          'no rows: the hint; %d with a tooltip: cut names, a button) the same as drawn here, pixel by pixel' % (len(shots), tips))


if __name__ == '__main__':
    main()
