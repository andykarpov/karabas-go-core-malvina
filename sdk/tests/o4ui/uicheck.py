#!/usr/bin/env python3
"""О4.7 o4ui: the ui library's window as the machine drew it against the same drawn here: each element from the
library's state (the "UIEL" lines of __mv_ui_dump) by the blitter's formulas (FILL, GRADV with its dither from
the rectangle's corner, GLYPH of the A4 marks and the fonts), the colours and marks from look.h, the layout of
OS-API 51 and the sketches o4-toolkit.png B / o4-ui.png.

  uicheck.py <frames dir> <run output> <look.h> <fonts dir>

"UISHOT name x y w h" (the content on the screen) then UIEL / UISET lines before the frame name_000.png; an
"UIALERT x y w h" section after them: the alert's content (its labels and buttons, the icon) is compared too."""
import os
import re
import sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4font', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
from mvfdraw import font, text, mask  # noqa: E402
import deskcheck as DK  # noqa: E402

LABEL, BUTTON, FIELD, CHECK, RADIO, LIST, TABS, SCROLL, DROP = range(1, 10)
OFF, DEFAULT = 0x10, 0x20
ROW, SB = 20, 16


def look_h(path):
    s = open(path).read()
    c = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'#define UI_(\w+) 0x([0-9A-F]{8})u', s)}
    marks = {}
    for m in re.finditer(r'#define UI_(\w+)_N (\d+)\nstatic const uint8_t ui_(\w+)\[\d+ \* (\d+)\] = \{(.*?)\};', s, re.S):
        n, rb = int(m.group(2)), int(m.group(4))
        b = np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{2})', m.group(5))], np.int32).reshape(n, rb)
        a = np.zeros((n, rb * 2), np.int32)
        a[:, 0::2] = b >> 4
        a[:, 1::2] = b & 15
        marks[m.group(3)] = a[:, :n]
    return c, marks


class Surf:
    """a window's content in RGB565 components, with the clip of mv_clip"""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.a = np.zeros((h, w, 3), np.int32)
        self.clip = (0, 0, w, h)

    def set_clip(self, r):
        if r is None:
            self.clip = (0, 0, self.w, self.h)
            return
        x, y, w, h = r
        x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, self.w), min(y + h, self.h)
        self.clip = (x0, y0, max(x1 - x0, 0), max(y1 - y0, 0))

    def rect(self, x, y, w, h, c):
        cx, cy, cw, ch = self.clip
        x0, y0, x1, y1 = max(x, cx), max(y, cy), min(x + w, cx + cw), min(y + h, cy + ch)
        if w > 0 and h > 0 and x1 > x0 and y1 > y0:
            self.a[y0:y1, x0:x1] = ((c >> 16 & 255) >> 3, (c >> 8 & 255) >> 2, (c & 255) >> 3)

    def frame(self, x, y, w, h, c, cut):
        self.rect(x + cut, y, w - 2 * cut, 1, c)
        self.rect(x + cut, y + h - 1, w - 2 * cut, 1, c)
        self.rect(x, y + 1, 1, h - 2, c)
        self.rect(x + w - 1, y + 1, 1, h - 2, c)

    def grad(self, x, y, w, h, top, bot):
        if w > 0 and h > 0:
            DK.gradv(self.a, x, y, w, h, top, bot)

    def mark(self, a4, x, y, c):
        mask(self.a, a4, x, y, c, self.clip)

    def text(self, f, x, y, raw, c):
        return text(self.a, f, x, y, raw, c, self.clip)


def width(f, raw):
    return text(np.zeros((40, 3000, 3), np.int32), f, 0, 20, raw, 0xFFFFFFFF, (0, 0, 3000, 40))


class El:
    def __init__(self, p):
        v = list(map(int, p[1:17]))
        (self.i, self.kind, self.flags, self.x, self.y, self.w, self.h, self.shown, self.value, self.max, self.pg,
         self.top, self.cur, self.anchor, self.scroll, self.hover) = v
        self.pressed = int(p[17])
        self.text = b'' if p[18] == '-' else bytes.fromhex(p[18])
        self.hint = b'' if p[19] == '-' else bytes.fromhex(p[19])
        self.rows = [b'' if r == '-' else bytes.fromhex(r) for r in p[20:]]


def bar_thumb(ln, value, mx, pg):
    room = ln - 2 * SB - 4
    if room < 16:
        return 0, 0          # too short: the arrows only
    sz = room * pg // (mx + pg) if mx + pg > 0 else room
    sz = min(max(sz, 16), room)
    return ((room - sz) * value // mx if mx > 0 else 0), sz


def draw(S, C, MK, r13, b13, els, focus, active, drop, ww, wh, ar_hv=-1, ar_hp=0, ar_pr=-1, ar_pp=0):
    def bar(idx, x, y, w, h, value, mx, pg):
        """o4-scroll.png B: flat arrows at the ends (a box under the pointer / pressed), the thumb between"""
        vert = w <= h
        S.rect(x, y, w, h, C['TRACK'])
        for part in (1, 2):
            ax, ay = x + (w - SB if not vert and part == 2 else 0), y + (h - SB if vert and part == 2 else 0)
            pr, hv = ar_pr == idx and ar_pp == part, ar_hv == idx and ar_hp == part
            if pr or hv:
                S.grad(ax + 1, ay + 1, SB - 2, SB - 2, C['PR_TOP' if pr else 'HV_TOP'], C['PR_BOT' if pr else 'HV_BOT'])
                S.frame(ax, ay, SB, SB, C['PR_LINE' if pr else 'ACC_L'], 1)
            S.mark(MK['ar_' + (('up', 'down') if vert else ('left', 'right'))[part - 1]], ax, ay, C['ARROW'])
        if vert:
            S.rect(x, y, 1, h, C['TRACK_EDGE'])
            pos, sz = bar_thumb(h, value, mx, pg)
            if sz:
                S.grad(x + 4, y + SB + 2 + pos, 9, sz, C['THUMB_TOP'], C['THUMB_BOT'])
        else:
            S.rect(x, y, w, 1, C['TRACK_EDGE'])
            pos, sz = bar_thumb(w, value, mx, pg)
            if sz:
                S.grad(x + SB + 2 + pos, y + 4, sz, 9, C['THUMB_TOP'], C['THUMB_BOT'])

    def halo(x, y, w, h):
        S.frame(x - 2, y - 2, w + 4, h + 4, C['HALO'], 1)

    S.set_clip(None)
    S.rect(0, 0, ww, wh, C['PAGE'])
    order = [e for e in els if e.kind == TABS] + [e for e in els if e.kind != TABS]
    for e in order:
        if not e.shown:
            continue
        foc, off = active and focus == e.i, (e.flags & OFF) != 0
        w = e.w
        if e.kind in (CHECK, RADIO):
            w = 24 + width(r13, e.text)
        if e.kind == LABEL and e.w == 0:
            w = width(r13, e.text)
        area = (e.x - 2, e.y - 2, w + 4, e.h + 4)
        S.set_clip(area)
        S.rect(*area, C['PAGE'])
        if e.kind == LABEL:
            S.text(r13, e.x, e.y + 13, e.text, C['OFF'] if off else C['TEXT'])
        elif e.kind == BUTTON:
            st = 3 if off else 2 if e.pressed and e.hover else 1 if e.hover else 0
            d = (e.flags & DEFAULT) != 0
            top, bot, line, tc = C['BT_TOP'], C['BT_BOT'], C['LINE'], C['TEXT']
            if st == 3:
                top, bot, line, tc = C['OFF_BG'], C['OFF_BOT'], C['OFF_LINE'], C['OFF']
            elif st == 2:
                top, bot, line = C['PR_TOP'], C['PR_BOT'], C['PR_LINE']
            elif st == 1:
                top, bot, line = C['HV_TOP'], C['HV_BOT'], C['ACC_L']
            if d and st != 3:
                top, bot, line, tc = C['ACC_L'], C['ACC'], C['DF_LINE'], C['WHITE']
                if st == 1:
                    top, bot = C['DF_HV_TOP'], C['DF_HV_BOT']
                if st == 2:
                    top, bot = C['DF_PR_TOP'], C['DF_PR_BOT']
            S.grad(e.x + 1, e.y + 1, e.w - 2, e.h - 2, top, bot)
            S.frame(e.x, e.y, e.w, e.h, line, 1)
            f = b13 if d else r13
            sh = 1 if st == 2 else 0
            tw, mk = width(f, e.text), 1 <= e.value <= 13   # OS-API 61 (л): a triangle, the text after it; 63, 81: the signs
            lx = e.x + (e.w - tw - ((16 + (4 if tw else 0)) if mk else 0)) // 2 + sh
            if mk:
                if e.value <= 4:
                    S.mark(MK['ar_' + ('up', 'down', 'left', 'right')[e.value - 1]], lx, e.y + (e.h - 16) // 2 + sh, C['OFF'] if off else C['ARROW'])
                else:               # OS-API 63: as the text (white on the default)
                    S.mark(MK['tr_' + ('play', 'pause', 'stop', 'prev', 'next', 'spk', 'spk0', 'rew', 'ff')[e.value - 5]], lx, e.y + (e.h - 16) // 2 + sh, tc)
                lx += 16 + (4 if tw else 0)
            S.text(f, lx, e.y + 18 + sh, e.text, tc)
            if foc:
                halo(e.x, e.y, e.w, e.h)
        elif e.kind == FIELD:
            S.rect(e.x, e.y, e.w, e.h, C['OFF_BG'] if off else C['FIELD'])
            S.frame(e.x, e.y, e.w, e.h, C['ACC'] if foc else C['OFF_LINE'] if off else C['LINE'], 0)
            if foc:
                S.frame(e.x - 1, e.y - 1, e.w + 2, e.h + 2, C['HALO'], 1)
            S.set_clip((e.x + 1, e.y + 1, e.w - 2, e.h - 2))
            tx = e.x + 6 - e.scroll
            if not e.text and e.hint and not foc:
                S.text(r13, tx, e.y + 17, e.hint, C['OFF'])
            a0, a1 = min(e.cur, e.anchor), max(e.cur, e.anchor)
            if foc and a1 > a0:
                x0, x1 = tx + width(r13, e.text[:a0]), tx + width(r13, e.text[:a1])
                S.rect(x0, e.y + 4, x1 - x0, 16, C['SEL'])
            S.text(r13, tx, e.y + 17, e.text, C['OFF'] if off else C['TEXT'])
            if foc and a1 == a0:
                S.rect(tx + width(r13, e.text[:e.cur]) + 1, e.y + 5, 1, 15, C['TEXT'])
        elif e.kind == CHECK:
            S.rect(e.x, e.y, 16, 16, C['OFF_BG'] if off else C['FIELD'])
            S.frame(e.x, e.y, 16, 16, C['OFF_LINE'] if off else C['LINE'], 0)
            if e.value:
                S.rect(e.x, e.y, 16, 16, C['CHECK_OFF'] if off else C['ACC'])
                S.mark(MK['check'], e.x, e.y, C['WHITE'])
            S.text(r13, e.x + 24, e.y + 13, e.text, C['OFF'] if off else C['TEXT'])
            if foc:
                halo(e.x, e.y, 16, 16)
        elif e.kind == RADIO:
            S.mark(MK['disc'], e.x, e.y, C['FIELD'])
            S.mark(MK['ring'], e.x, e.y, C['ACC'] if e.value and not off else C['OFF_LINE'] if off else C['LINE'])
            if e.value:
                S.mark(MK['dot'], e.x, e.y, C['CHECK_OFF'] if off else C['ACC'])
            S.text(r13, e.x + 24, e.y + 13, e.text, C['OFF'] if off else C['TEXT'])
            if foc:
                halo(e.x, e.y, 16, 16)
        elif e.kind == LIST:
            rows = (e.h - 2) // ROW
            hasbar = len(e.rows) > rows
            rw = e.w - 2 - (SB + 1 if hasbar else 0)
            S.rect(e.x, e.y, e.w, e.h, C['FIELD'])
            S.frame(e.x, e.y, e.w, e.h, C['LINE'], 0)
            S.set_clip((e.x + 1, e.y + 1, rw, e.h - 2))
            for k in range(rows):
                r = e.top + k
                if r >= len(e.rows):
                    break
                yy = e.y + 1 + ROW * k
                lit = r == e.value
                if lit:
                    S.rect(e.x + 1, yy, rw, ROW, C['ACC'] if foc else C['LIST_GREY'])
                S.text(r13, e.x + 8, yy + 15, e.rows[r], C['WHITE'] if lit and foc else C['OFF'] if off else C['TEXT'])
            S.set_clip(area)
            if hasbar:
                bar(e.i, e.x + e.w - 1 - SB, e.y + 1, SB, e.h - 2, e.top, len(e.rows) - rows, rows)
        elif e.kind == TABS:
            xx = e.x
            for k, n in enumerate(e.rows):
                act = k == e.value
                f = b13 if act else r13
                tw = width(f, n) + 24
                if act:
                    S.rect(xx, e.y, tw, 26, C['PAGE'])
                    S.frame(xx, e.y, tw, 27, C['LINE'], 1)
                    S.rect(xx + 1, e.y, tw - 2, 2, C['ACC'])
                    S.text(f, xx + 12, e.y + 18, n, C['TEXT'])
                    if foc:
                        S.rect(xx + 6, e.y + 22, tw - 12, 2, C['HALO'])
                else:
                    S.grad(xx + 1, e.y + 4, tw - 2, 21, C['TAB_TOP'], C['TAB_BOT'])
                    S.frame(xx, e.y + 3, tw, 23, C['TAB_LINE'], 1)
                    S.text(f, xx + 12, e.y + 19, n, C['TAB_TEXT'])
                xx += tw + 2
            S.rect(e.x, e.y + 26, e.w, 1, C['LINE'])
        elif e.kind == SCROLL:
            bar(e.i, e.x, e.y, e.w, e.h, e.value, e.max, e.pg)
        elif e.kind == DROP:
            opn = drop == e.i
            top = C['PR_TOP'] if opn else C['OFF_BG'] if off else C['BT_TOP']
            bot = C['PR_BOT'] if opn else C['OFF_BOT'] if off else C['BT_BOT']
            S.grad(e.x + 1, e.y + 1, e.w - 2, e.h - 2, top, bot)
            S.frame(e.x, e.y, e.w, e.h, C['PR_LINE'] if opn else C['OFF_LINE'] if off else C['LINE'], 1)
            S.set_clip((e.x + 1, e.y + 1, e.w - 26, e.h - 2))
            if 0 <= e.value < len(e.rows):
                S.text(r13, e.x + 8, e.y + 18, e.rows[e.value], C['OFF'] if off else C['TEXT'])
            S.set_clip(area)
            S.mark(MK['down'], e.x + e.w - 22, e.y + 5, C['OFF'] if off else C['TEXT'])
            if foc and not opn:
                halo(e.x, e.y, e.w, e.h)
    S.set_clip(None)


RIGHT, BOTTOM, WIDE, TALL = 1, 2, 4, 8


def place_check(shots):
    """the frame after the resize: every element where its flags put it, from its place at the first size"""
    base = {s['name']: s for s in shots}
    a, b = base['u1'], base['u2']
    dw, dh = b['set'][3] - a['set'][3], b['set'][4] - a['set'][4]
    bad = 0
    for e0, e1 in zip(a['els'], b['els']):
        want = (e0.x + (dw if e0.flags & RIGHT else 0), e0.y + (dh if e0.flags & BOTTOM else 0),
                e0.w + (dw if e0.flags & WIDE else 0), e0.h + (dh if e0.flags & TALL else 0))
        if (e1.x, e1.y, e1.w, e1.h) != want:
            print('uicheck: after the resize (+%d, +%d) element %d at %s, its flags say %s' % (dw, dh, e1.i, (e1.x, e1.y, e1.w, e1.h), want))
            bad += 1
    if not dw or not dh or len(a['els']) != len(b['els']):
        print('uicheck: no resize between u1 and u2')
        bad += 1
    return bad


def compare(fdir, name, x, y, S, tag, m=None):
    png = os.path.join(fdir, name + '_000.png')
    if not os.path.exists(png):
        print('uicheck: no frame', png)
        return 1
    im = np.asarray(Image.open(png).convert('RGB')).astype(np.int32)[y:y + S.h, x:x + S.w]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
    diff = np.any(got != S.a, axis=2)
    if m:                            # a menu over it (and its shadow): not compared there
        mx, my, mw, mh = m
        diff[max(my, 0):max(my + mh, 0), max(mx, 0):max(mx + mw, 0)] = False
    nd = int(diff.sum())
    if not nd:
        return 0
    ys, xs = np.nonzero(diff)
    print('uicheck: %s (%s): %d pixels differ, first at (%d, %d) of the content: frame %s, here %s; rows %d..%d, columns %d..%d'
          % (name, tag, nd, xs[0], ys[0], tuple(got[ys[0], xs[0]]), tuple(S.a[ys[0], xs[0]]), ys.min(), ys.max(), xs.min(), xs.max()))
    Image.fromarray((S.a.astype(np.uint8) << np.array([3, 2, 3], np.uint8))).save(os.path.join(fdir, '%s_%s_ref.png' % (name, tag)))
    return 1


def dialog_check(fdir, name, ax, ay, aw, lh):
    """an alert is a dialog (MV_WIN_DIALOG): its title bar plain where minimise and maximise would be"""
    fh = open(os.path.join(os.path.dirname(lh), '..', 'wm', 'frame.h')).read()
    TB = int(re.search(r'#define DECO_TB (\d+)', fh).group(1))
    im = np.asarray(Image.open(os.path.join(fdir, name + '_000.png')).convert('RGB')).astype(np.int32)
    cells = im[ay - TB + 2:ay - 2, ax + aw - 3 * TB + 2:ax + aw - TB - 2]
    if cells.size and np.all(cells == cells[0, 0]):
        return 0
    print('uicheck: %s: the alert\'s title has something where minimise / maximise would be (not a dialog)' % name)
    return 1


def main():
    fdir_frames, run, lh, fdir = sys.argv[1:5]
    C, MK = look_h(lh)
    r13, b13 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Bold', 13)
    shots, cur = [], None
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'UISHOT':
            cur = {'name': p[1], 'at': list(map(int, p[2:6])), 'els': [], 'set': None, 'alert': None, 'mask': None}
            shots.append(cur)
        elif p[0] == 'UIMASK' and cur is not None:
            cur['mask'] = list(map(int, p[1:5]))
        elif p[0] == 'UIALERT' and cur is not None and len(p) == 5:
            cur['alert'] = {'at': list(map(int, p[1:5])), 'els': [], 'set': None}
        elif p[0] in ('UIEL', 'UISET') and cur is not None:
            tgt = cur['alert'] if cur['alert'] else cur
            if p[0] == 'UIEL':
                tgt['els'].append(El(p))
            else:
                tgt['set'] = list(map(int, p[1:10]))
    if len(shots) < 11 or any(s['set'] is None for s in shots) or not any(s['alert'] for s in shots):
        print('uicheck: no 11 UISHOT sections with UISET (one with an UIALERT)')
        sys.exit(1)
    bad = place_check(shots)
    for s in shots:
        x, y, w, h = s['at']
        S = Surf(w, h)
        draw(S, C, MK, r13, b13, s['els'], *s['set'])
        if s['alert']:
            a = s['alert']
            ax, ay, aw, ah = a['at']
            A = Surf(aw, ah)
            draw(A, C, MK, r13, b13, a['els'], *a['set'])
            A.mark(MK['alert'], 16, 15, C['ALERT'])
            A.text(b13, 28, 34, b'!', C['WHITE'])
            bad += compare(fdir_frames, s['name'], ax, ay, A, 'alert')
            bad += dialog_check(fdir_frames, s['name'], ax, ay, aw, lh)
        else:
            bad += compare(fdir_frames, s['name'], x, y, S, 'window', s['mask'])
    if bad:
        sys.exit(1)
    print('uicheck: 11 frames (the dialog, the focus on each kind, the drop-down open, a scroll arrow lit and held, after a resize - each element where its flags put it -, an alert) the same as drawn here from the library\'s state, '
          'look.h and the font files by the blitter\'s formulas, pixel by pixel')


if __name__ == '__main__':
    main()
