#!/usr/bin/env python3
"""О7.2 (OS-API 64): the system sounds of mv_beep, made here (no foreign samples): /disk/System/Sounds/info.wav,
warning.wav, error.wav - WAV PCM 16 bit, 48000 Hz, mono, short tones with a soft attack and decay. Integer
arithmetic only (a sine table of 4096 steps): the same bytes on any host.
Б1.3: the Clock's timer: timer-bell.wav (Звонок), timer-chime.wav (Колокольчик), timer-gong.wav (Гонг), ~1.2-2 s each
(the Clock repeats one until «Стоп»).

  mksounds.py <out dir>
"""
import math
import os
import struct
import sys

RATE = 48000
SINE = [round(32767 * math.sin(2 * math.pi * i / 4096)) for i in range(4096)]   # rounded once: the table is the sound


def tone(freq, ms, amp, attack_ms=6, decay_ms=None, harm=0):
    """a tone: amp 0..32767, a linear attack, an exponential-like decay (quadratic), harm = 2nd harmonic share in %"""
    n = RATE * ms // 1000
    a = RATE * attack_ms // 1000
    d = n if decay_ms is None else RATE * decay_ms // 1000
    out = []
    step = freq * 4096 * 65536 // RATE      # 16.16 phase step in table units
    ph = 0
    for i in range(n):
        s = SINE[(ph >> 16) & 4095]
        if harm:
            s = (s * (100 - harm) + SINE[((ph >> 15)) & 4095] * harm) // 100
        env = 1024
        if i < a:
            env = env * i // a
        k = n - i                              # the tail: (k / d)^2
        if k < d:
            env = env * k * k // (d * d)
        out.append(s * amp // 32767 * env // 1024)
        ph += step
    return out


def mix(*parts):
    """tones laid over each other (their sum, cut at 16 bit by wav())"""
    n = max(len(p) for p in parts)
    return [sum(p[i] for p in parts if i < len(p)) for i in range(n)]


def silence(ms):
    return [0] * (RATE * ms // 1000)


def wav(path, frames):
    data = b''.join(struct.pack('<h', max(-32768, min(32767, x))) for x in frames)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, RATE, RATE * 2, 2, 16))
        f.write(b'data' + struct.pack('<I', len(data)) + data)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    # info: two soft rising notes (E6, A6)
    wav(os.path.join(out, 'info.wav'), tone(1319, 70, 9000, decay_ms=60) + tone(1760, 110, 9000, decay_ms=100))
    # warning: two equal mid notes
    wav(os.path.join(out, 'warning.wav'), tone(880, 80, 11000, decay_ms=50, harm=20) + silence(40)
        + tone(880, 80, 11000, decay_ms=50, harm=20))
    # error: a low falling pair
    wav(os.path.join(out, 'error.wav'), tone(523, 90, 13000, decay_ms=40, harm=30) + tone(392, 160, 13000, decay_ms=140, harm=30))
    # Б1.3 timer: bell - a phone-like ring, two close notes fast, twice
    ring = []
    for _ in range(8):
        ring += tone(1175, 40, 9000, attack_ms=2, harm=25) + tone(1397, 40, 9000, attack_ms=2, harm=25)
    wav(os.path.join(out, 'timer-bell.wav'), ring + silence(250) + ring + silence(300))
    # chime - three high bell strokes (a fifth and an octave over, decaying)
    def stroke(f, ms):
        return mix(tone(f, ms, 8000, attack_ms=3, decay_ms=ms), tone(f * 2, ms // 2, 3000, attack_ms=3, decay_ms=ms // 2),
                   tone(f * 3, ms // 3, 1500, attack_ms=3, decay_ms=ms // 3))
    wav(os.path.join(out, 'timer-chime.wav'), stroke(1568, 420) + stroke(1319, 420) + stroke(1047, 700))
    # gong - one low stroke, its overtones slightly off, a long decay
    wav(os.path.join(out, 'timer-gong.wav'), mix(tone(196, 2000, 11000, attack_ms=8, decay_ms=2000, harm=15),
                                                tone(415, 1300, 5000, attack_ms=8, decay_ms=1300),
                                                tone(587, 800, 3000, attack_ms=8, decay_ms=800)))


if __name__ == '__main__':
    main()
