#!/usr/bin/env python3
"""О10.4 o10ui: the sound of sound.bas from the emulator (--wav: 48 kHz stereo 16 bit; --midi: a hex byte a line).
sound.bas is the first program: its sounds are the first ones.
  BEEP 880, 300       the first sound: 0.3 s, 880 Hz
  PLAY "a.wav"        then 0.4 s of 441 Hz (mksnd.py), as loud as the BEEP (both a square of 6000)
  PLAY "a.mid"        the MIDI bytes: note on 60, 64, 67, 72 on channel 0, in order; cut by the next PLAY: all notes
                      off on the 16 channels after them
  PLAY "a.mod" ...    the MOD heard after the WAV (the MIDI is no sound here), PLAY STOP: cut within 0.4 s + the
                      buffers (its song is longer)
  sndcheck.py <wav> <midi>"""
import struct
import sys

RATE = 48000


def segments(x, thr=300, gap=0.03):
    """the sounding parts (start, end) in samples: |x| > thr, gaps shorter than gap merged"""
    seg, start, last = [], None, None
    g = int(gap * RATE)
    for i, v in enumerate(x):
        if abs(v) > thr:
            if start is None:
                start = i
            elif i - last > g:
                seg.append((start, last + 1))
                start = i
            last = i
    if start is not None:
        seg.append((start, last + 1))
    return seg


def freq(x, a, b):
    """from the sign changes between a and b (the middle half: no fades)"""
    q = (b - a) // 4 if b - a > RATE // 20 else 0
    a, b = a + q, b - q
    n = sum(1 for i in range(a + 1, b) if (x[i - 1] < 0) != (x[i] < 0))
    return n / 2 / ((b - a) / RATE)


def main():
    wav, midi = sys.argv[1:3]
    d = open(wav, 'rb').read()
    pcm = d[44:]
    x = [struct.unpack_from('<h', pcm, i)[0] for i in range(0, len(pcm) - 3, 4)]   # the left channel
    seg = segments(x)
    bad = 0

    def check(what, ok, got=''):
        nonlocal bad
        print('sndcheck: %-60s %s %s' % (what, 'ok' if ok else 'WRONG', got))
        bad += 0 if ok else 1
    print('sndcheck: the sounding parts (s): ' + ' '.join('%.3f-%.3f' % (a / RATE, b / RATE) for a, b in seg[:8]))
    if len(seg) < 2:
        check('two sounds or more', False, len(seg))
        return 1
    a0, b1 = seg[0]                     # the BEEP, the WAV right after it (BEEP waited): one part, split by the pitch
    w = RATE // 100
    k = a0 + w
    while k + w < b1 and freq(x, k, k + 2 * w) > 660:
        k += w
    b0 = a1 = k + w // 2                # the change within 10 ms
    fine = segments(x[:b1], gap=0.005)  # a pause between them (BEEP's stream out, PLAY's in): split there
    if len(fine) >= 2 and fine[0][0] == a0:
        b0, a1 = fine[0][1], fine[1][0]
    check('BEEP: 0.3 s, then the WAV (it waited)', abs((b0 - a0) / RATE - 0.3) < 0.015, '%.3f' % ((b0 - a0) / RATE))
    check('BEEP: 880 Hz', abs(freq(x, a0, b0) - 880) < 15, '%.0f' % freq(x, a0, b0))
    check('PLAY a.wav: 0.4 s', abs((b1 - a1) / RATE - 0.4) < 0.015, '%.3f' % ((b1 - a1) / RATE))
    check('PLAY a.wav: 441 Hz', abs(freq(x, a1, b1) - 441) < 10, '%.0f' % freq(x, a1, b1))
    pb = max(abs(v) for v in x[a0 + (b0 - a0) // 4:b0 - (b0 - a0) // 4])
    pw = max(abs(v) for v in x[a1 + (b1 - a1) // 4:b1 - (b1 - a1) // 4])
    check('PLAY a.wav: as loud as the BEEP (both 6000: its bytes in order)', 0.8 < pw / max(pb, 1) < 1.25, '%d / %d' % (pw, pb))
    rest = [(a, b) for a, b in seg[1:] if a < b1 + 4 * RATE]
    heard = sum(b - a for a, b in rest) / RATE
    span = (rest[-1][1] - rest[0][0]) / RATE if rest else 0
    check('PLAY a.mod: heard, PLAY STOP cut it (0.4 s + a little)', 0.2 < heard and span < 0.6, '%.3f in %.3f' % (heard, span))
    b = [int(v, 16) for v in open(midi).read().split()]
    s = bytes(b)
    at, ok = 0, True
    for n in (60, 64, 67, 72):
        k = s.find(bytes([0x90, n, 0x60]), at)
        ok = ok and k >= 0
        at = k + 3 if k >= 0 else at
    check('PLAY a.mid: its 4 notes in order', ok)
    check('  cut by the next PLAY: all notes off on the 16 channels',
          ok and all(s.find(bytes([0xB0 | c, 0x7B, 0]), at) >= 0 for c in range(16)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
