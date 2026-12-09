#!/usr/bin/env python3
"""О7.4 o7ui: the window with the ui's slider and the buttons' signs (OS-API 63; sketch o7-media.png) against the
same drawn here from the library's state (the UIEL / UIMIN / UISET lines of __mv_ui_dump), look.h and the fonts:

- a button with a sign (value 5..11: play, pause, stop, prev, next, speaker, muted): the sign 16 in the text's
  colour (white on the default, OFF when off), alone in the middle or before its text, 4 apart (uicheck.py's draw);
- the slider (SLIDER): w > h along x, else along y with min at the bottom; the groove 4 wide from 9 in to 9 in
  (GROOVE; off: OFF_LINE), the part from min to the knob ACC (off: CHECK_OFF), the knob 14 (its fill WHITE / OFF_BG,
  its ring KNOB_LINE / OFF_LINE) centred at (value - min) * len / (max - min); the focus: the halo around the knob.

  o7uicheck.py <frames dir> <run output> <look.h> <fonts dir>"""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4ui', 'o4font'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import uicheck as UC  # noqa: E402
from mvfdraw import font  # noqa: E402

SLIDER, OFF, IN = 15, 0x0010, 9


def slider(S, C, MK, e, mn, foc):
    off = (e.flags & OFF) != 0
    vert = e.w <= e.h
    cx, cy = e.x + e.w // 2, e.y + e.h // 2
    a = (e.y if vert else e.x) + IN
    b = (e.y + e.h if vert else e.x + e.w) - IN
    span = e.max - mn
    d = (e.value - mn) * (b - a) // span if span > 0 else 0
    k = b - d if vert else a + d
    S.set_clip((e.x - 2, e.y - 2, e.w + 4, e.h + 4))
    groove, part = C['OFF_LINE' if off else 'GROOVE'], C['CHECK_OFF' if off else 'ACC']
    if vert:
        S.rect(cx - 2, a, 4, b - a, groove)
        S.rect(cx - 2, k, 4, b - k, part)
        kx, ky = cx - 7, k - 7
    else:
        S.rect(a, cy - 2, b - a, 4, groove)
        S.rect(a, cy - 2, k - a, 4, part)
        kx, ky = k - 7, cy - 7
    S.mark(MK['knob'], kx, ky, C['OFF_BG' if off else 'WHITE'])
    S.mark(MK['knob_ring'], kx, ky, C['OFF_LINE' if off else 'KNOB_LINE'])
    if foc:
        S.frame(kx - 2, ky - 2, 18, 18, C['HALO'], 1)
    S.set_clip(None)


def main():
    fdir_frames, run, lh, fdir = sys.argv[1:5]
    C, MK = UC.look_h(lh)
    r13, b13 = font(fdir, 'LiberationSans', 'Regular', 13), font(fdir, 'LiberationSans', 'Bold', 13)
    shots, cur = [], None
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'UISHOT':
            cur = {'name': p[1], 'at': tuple(map(int, p[2:6])), 'els': [], 'min': {}}
        elif cur is None:
            continue
        elif p[0] == 'UIEL':
            cur['els'].append(UC.El(p))
        elif p[0] == 'UIMIN':
            cur['min'][int(p[1])] = int(p[2])
        elif p[0] == 'UISET':
            cur['focus'], cur['active'] = int(p[1]), int(p[2])
        elif p[0] == 'EMU' and p[1:3] == ['SHOTS', '1']:
            shots.append(cur)
            cur = None
    if len(shots) < 4:
        print('o7uicheck: %d shots' % len(shots))
        sys.exit(1)
    bad = nsl = 0
    for sh in shots:
        x, y, w, h = sh['at']
        S = UC.Surf(w, h)
        UC.draw(S, C, MK, r13, b13, sh['els'], sh['focus'], sh['active'], -1, w, h)
        for e in sh['els']:
            if e.kind == SLIDER and e.shown:
                if e.i not in sh['min']:
                    print('o7uicheck: %s: slider %d without its UIMIN' % (sh['name'], e.i))
                    bad += 1
                    continue
                slider(S, C, MK, e, sh['min'][e.i], sh['active'] and sh['focus'] == e.i)
                nsl += 1
        bad += UC.compare(fdir_frames, sh['name'], x, y, S, 'o7ui')
    if bad:
        sys.exit(1)
    print('o7uicheck: %d frames (buttons with a sign: alone, with a text, default, pressed, off; %d sliders: horizontal, '
          'vertical, min below 0, off, the focus\'s halo) the same as drawn here, pixel by pixel' % (len(shots), nsl))


if __name__ == '__main__':
    main()
