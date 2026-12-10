#!/usr/bin/env python3
"""Б1.3 b1clock: the Clock's frames, its clock.cfg against the references (--update: written, after a look); the
sound: the emulator's SND output has the timer's chime (not silent) after the end.

  clockcheck.py <run output> <shots dir> <ref dir> <out.wav> [--update]

CLOCKSHOT <name> x y w h: <shots>/<name>_000.png cropped to it = <ref>/<name>.png; CLOCKCFG lines = <ref>/clock.cfg."""
import os
import struct
import sys
from PIL import Image

FRAMES = 11


def heard(path):
    """the SND output (48 kHz stereo 16 bit): ms louder than 1/64 of the full scale; the left channel's sign changes
    a ms there (the chime: a few; noise, e.g. bytes in the wrong order: about 24)"""
    try:
        b = open(path, 'rb').read()
    except OSError:
        return 0, 0
    at = b.find(b'data')
    if at < 0:
        return 0, 0
    pcm = b[at + 8:]
    n = len(pcm) // 4
    loud, cross = 0, 0
    for ms in range(n // 48):
        v = struct.unpack_from('<%dh' % 96, pcm, ms * 192)[0::2]
        if max(abs(x) for x in v) > 512:
            loud += 1
            cross += sum(1 for a, c in zip(v, v[1:]) if (a < 0) != (c < 0))
    return loud, (cross / loud if loud else 0)


def main():
    run, shots, ref, wav = sys.argv[1:5]
    update = '--update' in sys.argv
    bad, n, cfg = 0, 0, []
    for line in open(run, errors='replace'):
        if line.startswith('CLOCKCFG '):
            cfg.append(line[9:].rstrip('\n'))
        if not line.startswith('CLOCKSHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            os.makedirs(ref, exist_ok=True)
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('clockcheck: frame %s: not as %s' % (name, r))
            bad += 1
    rc = os.path.join(ref, 'clock.cfg')
    text = '\n'.join(cfg) + '\n'
    if update:
        open(rc, 'w').write(text)
    elif not os.path.exists(rc) or open(rc).read() != text:
        print('clockcheck: clock.cfg not as %s:\n%s' % (rc, text))
        bad += 1
    if n != FRAMES or not cfg:
        print('clockcheck: %d frames, %d lines of clock.cfg' % (n, len(cfg)))
        bad += 1
    ms, zc = heard(wav)
    if ms < 300 or zc > 12:
        print('clockcheck: the timer\'s sound: %d ms heard (300 at least), %.1f sign changes a ms (12 at most)' % (ms, zc))
        bad += 1
    if not bad:
        print('clockcheck: %d frames and clock.cfg %s; the sound heard %d ms (%.1f sign changes a ms)' % (n, 'written' if update else 'as the references', ms, zc))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
