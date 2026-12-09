#!/usr/bin/env python3
"""О7.4 o7set: «Настройки» — Звук: the tone of «Проверить звук» on the emulator's --wav and the frames.

  setsndcheck.py <out.wav> <run output> <shots dir> <ref dir> [--update]

The tone (apps/settings/settings.c sound_test): 660 Hz triangle, 0.4 s at 48 kHz mono, 10 ms in, the rest out; heard
at master 128 (VOL 127: x * 128 >> 8, docs/HW.md), sample by sample, the only sound of the run. The frames (SETSHOT):
the window 660 x 440 against ref/<name>.png (--update: written, after a look)."""
import os
import struct
import sys


def tone():
    out, ph = [], 0
    for k in range(19200):
        ph = (ph + 660 * 65536 // 48000) & 0xFFFF
        tri = ph - 16384 if ph < 32768 else 49152 - ph
        env = k * 256 // 480 if k < 480 else (19200 - k) * 256 // (19200 - 480)
        v = int(tri * env / 512)                # C: truncated toward 0
        out.append(v)
    return out


def main():
    wav, run, shots, ref = sys.argv[1:5]
    update = '--update' in sys.argv
    bad = 0
    raw = open(wav, 'rb').read()
    pcm = raw[raw.index(b'data') + 8:]
    fr = [struct.unpack('<hh', pcm[i:i + 4]) for i in range(0, len(pcm) - 3, 4)]
    nz = [i for i, f in enumerate(fr) if f != (0, 0)]
    want = [((v * 128) >> 8, (v * 128) >> 8) for v in tone()]
    w0 = next(i for i, f in enumerate(want) if f != (0, 0))
    if not nz:
        print('setsndcheck: no tone in the output')
        bad += 1
    else:
        st = nz[0] - w0
        got = fr[st:st + len(want)]
        if got != want:
            i = next((k for k, (g, w) in enumerate(zip(got, want)) if g != w), min(len(got), len(want)))
            print('setsndcheck: the tone from %d: first wrong at %d: %s, want %s' % (st, i, got[i] if i < len(got) else None, want[i]))
            bad += 1
        if any(f != (0, 0) for f in fr[st + len(want):]):
            print('setsndcheck: sound after the tone')
            bad += 1
    from PIL import Image
    n = 0
    for line in open(run, errors='replace'):
        if not line.startswith('SETSHOT '):
            continue
        name, cx, cy = line.split()[1], int(line.split()[2]), int(line.split()[3])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((cx - 1, cy - 25, cx + 659, cy + 415))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('setsndcheck: frame %s: not as %s' % (name, r))
            bad += 1
    if not n:
        bad += 1
    if not bad:
        print('setsndcheck: «Проверить звук»: %d frames sample by sample at master 128; %d frames %s' % (len(want), n, 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
