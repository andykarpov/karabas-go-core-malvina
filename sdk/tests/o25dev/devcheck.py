#!/usr/bin/env python3
"""О25 o25dev: what the test sent to the synth, to the PC and to the LED matrix.  devcheck.py midi.txt pc.txt matrix.txt"""
import sys

def rd(f): return ' '.join(open(f).read().split())

SYNTH = ('90 3C 40 90 3E 40 90 3C 00 F8 C1 05 F0 7E 7F 09 01 F7 80 3E 00 F8 95 30 31'
         ' B0 7B 00 B5 7B 00'           # the program takes the input
         ' 92 30 30 F0 01 F7 B2 7B 00'  # the child ended; thru 0
         ' F0 7F 7F 04 01 7F 7F F7 F0 7F 7F 04 01 7F 7F F7'   # the volume: the first mv_snd_set, snd's start
         ' 94 30 30 C0 07')             # thru 1; mv_midi_send to both

def frame(px, bright):
    o = []
    for half in (0, 1):
        for y in range(8):
            p = px[16 * y + 8 * half:][:8]
            o.append('62 %04X' % ((half * 16 + y) << 8 | sum(1 << x for x in range(8) if p[x] in (1, 2))))
            o.append('62 %04X' % ((half * 16 + 8 + y) << 8 | sum(1 << x for x in range(8) if p[x] in (2, 3))))
    return o + ['60 %04X' % (2 | (4 | (bright - 1) << 4 if bright else 0))]

a = [(i * 7 + i // 16) & 3 for i in range(128)]
b = [0] * 128
b[15], b[112], b[8] = 1, 3, 2
off = ['60 0009']
MTX = ' '.join(off + frame(a, 16) + off + frame(b, 0) + off + frame(b, 1) + off)

bad = 0
for what, got, want in (('synth', rd(sys.argv[1]), SYNTH), ('PC', rd(sys.argv[2]), '90 40 41 C0 07'), ('matrix', rd(sys.argv[3]), MTX)):
    if got != want:
        bad = 1
        print(f'devcheck: {what} WRONG\n  got  {got}\n  want {want}')
if not bad: print('devcheck: the synth, the PC and the matrix got what they should')
sys.exit(bad)
