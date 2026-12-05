#!/usr/bin/env python3
"""О4.6 o4font: the frame the machine drew, against the same strings drawn here from the font files.

  fontcheck.py <frame.png> <run output> <fonts dir>

The run says every fill ("FONTFILL x y w h argb") and every string ("FONTTEXT family style px x y argb
clip_x clip_y clip_w clip_h advance hex-bytes"). Here: the glyphs from the committed .mvf files, read by
this script's own parser (not by the C code); UTF-8 read as mv_text reads it (a broken byte: U+FFFD); a
character the file has not: '?'; the clip with a glyph's first column made even (a column more cut); the
blitter's GLYPH mix (docs/HW.md) into RGB565. The whole 800x600 frame must be the same, pixel by pixel
(compared as RGB565), and every advance. The files against the host's TrueType: run.sh, apart."""
import os
import sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mvfdraw import font, text  # noqa: E402


def main():
    shot, run, fdir = sys.argv[1], sys.argv[2], sys.argv[3]
    ref = np.zeros((600, 800, 3), np.int32)            # RGB565 planes: r5 g6 b5
    wrong_adv, n = [], 0
    for ln in open(run, encoding='utf-8', errors='replace'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'FONTFILL':
            x, y, w, h = map(int, p[1:5])
            c = int(p[5], 16)
            ref[y:y + h, x:x + w] = ((c >> 16 & 255) >> 3, (c >> 8 & 255) >> 2, (c & 255) >> 3)
        elif p[0] == 'FONTTEXT':
            n += 1
            fam, style, px, x, y = p[1], p[2], int(p[3]), int(p[4]), int(p[5])
            c = int(p[6], 16)
            clip = tuple(map(int, p[7:11]))
            adv_said = int(p[11])
            raw = bytes.fromhex(p[12]) if len(p) > 12 else b''
            adv = text(ref, font(fdir, fam, style, px), x, y, raw, c, clip)
            if adv != adv_said:
                wrong_adv.append('%s %s %d "%s": %d, here %d' % (fam, style, px, raw.decode('utf-8', 'replace'), adv_said, adv))
    if not n:
        print('fontcheck: no FONTTEXT lines')
        sys.exit(1)
    if not os.path.exists(shot):
        print('fontcheck: no frame', shot)
        sys.exit(1)
    im = np.asarray(Image.open(shot).convert('RGB')).astype(np.int32)[:600, :800]
    got = np.dstack([im[..., 0] >> 3, im[..., 1] >> 2, im[..., 2] >> 3])
    diff = np.any(got != ref, axis=2)
    bad = int(diff.sum())
    for w in wrong_adv:
        print('fontcheck: advance', w)
    if bad:
        ys, xs = np.nonzero(diff)
        print('fontcheck: %d pixels differ, first at (%d, %d): frame %s, here %s; rows %d..%d'
              % (bad, xs[0], ys[0], tuple(got[ys[0], xs[0]]), tuple(ref[ys[0], xs[0]]), ys.min(), ys.max()))
        Image.fromarray(((ref.astype(np.uint8) << np.array([3, 2, 3], np.uint8)))).save(os.path.join(os.path.dirname(shot), 'font_ref.png'))
    if bad or wrong_adv:
        sys.exit(1)
    print('fontcheck: %d strings, the frame the same as drawn here from the font files, pixel by pixel; the advances the same' % n)


if __name__ == '__main__':
    main()
