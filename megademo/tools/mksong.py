#!/usr/bin/env python3
"""A song of the megademo: the tune by steps (music/*.txt) and the arrangement for the SAM2695 (here) -> MIDI bytes by
ticks of 10 ms, 16 a step.   mksong.py music/part1.txt song1 art/song1.c [out.mid]"""
import re, sys
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}; T = 16; BAR = 16 * T
def num(s): return N[s[0]] + ('#' in s) + 12 * (int(re.search(r'\d', s).group()) + 1)
#       channel, program, volume, pan, reverb, chorus
INS = {'bass': (0, 38, 112, 64, 8, 0), 'pluck': (1, 28, 74, 40, 40, 0), 'gtr': (2, 30, 66, 84, 40, 20), 'lead': (3, 81, 96, 60, 80, 40), 'low': (4, 80, 58, 76, 70, 40),
       'solo': (5, 80, 92, 64, 90, 60), 'soft': (6, 82, 62, 50, 90, 40), 'pad': (7, 89, 78, 64, 90, 60), 'str': (8, 50, 60, 90, 90, 40), 'rev': (10, 119, 96, 64, 60, 0)}
KICK, SNARE, CLAP, HAT, OPEN, CRASH, RIDE, TAMB = 36, 40, 39, 42, 46, 49, 51, 54
pat, order, o = {}, [], 0
for l in open(sys.argv[1]):
    if l[0] == '#' or not l.strip(): continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); assert len(v) == 16, k; pat[k] = v
ev = []
def msg(t, rank, *b): ev.append((t, rank, len(ev), bytes(b)))
def note(ins, st, ln, p, v):                             # st, ln in steps from the beginning
    c = INS[ins][0]; a = round(st * T); msg(a, 2, 0x90 | c, p, v); msg(max(a + 1, round((st + ln) * T) - 1), 0, 0x90 | c, p, 0)
def drum(st, p, v): msg(round(st * T), 1, 0x99, p, v)
def line(part):                                          # one voice as notes: (step, length, name)
    r = []
    for i, tok in enumerate(part):
        if tok == '-' and r and r[-1][0] + r[-1][1] == i: r[-1][1] += 1
        elif tok not in '.-': r.append([i, 1, tok])
    return r
CHORD = {'A0': (56, 59, 63), 'A1': (56, 59, 63), 'A4': (56, 59, 63), 'A2': (56, 61, 64), 'A3': (58, 63, 66)}
bars = len(order); whole = lambda k: [pat[b[k]][i] for b in order for i in range(16)]
SECT = {4, 12, 16, 20, 24, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 76, 80, 84, 88, 92, 96}
for b, (a, g, c) in enumerate(order):
    s0 = b * 16; solo = 44 <= b < 68 or b >= 88; last = b == bars - 1; run = b >= 4
    for i, tok in enumerate(pat[a]):                     # the bass walks an octave under the tune's lowest voice
        if tok == '.': continue
        if tok[:2] == 'SL' or (last and i > 7):
            for k in (0, .5): drum(s0 + i + k, (50, 48, 45, 41)[min(3, (i - 7) if i > 7 else 0)], 112)
            continue
        p = num(tok); note('bass', s0 + i, .8, p - 12, 112 if i % 4 == 0 else 98); note('pluck', s0 + i, .55, p, 88 if i % 2 == 0 else 70)
    for i, tok in enumerate(pat[g]):
        if tok == 'RI': note('rev', s0 + i, 4, 60, 100) if pat[g][i - 1] != 'RI' else None
        elif tok == 'roll':
            drum(s0 + i, KICK if i % 4 == 0 else HAT, 108); drum(s0 + i, SNARE, 52 + (b - 2) * 24 + i * 2)
            if b == 3 and i >= 8: drum(s0 + i + .5, SNARE, 80 + i * 2)
        elif tok != '.':
            p = num(tok)
            if g == 'B1': note('gtr', s0 + i, .6, p, 40 + i * 5)
            elif not (last and i > 7): note('gtr', s0 + i, .7, p, 100); note('gtr', s0 + i, .7, p + 7, 92)
    if b >= 2:
        for p in CHORD[a]: note('pad', s0, 15.6, p, 74); note('str', s0, 15.6, p + 12, 66) if b % 32 >= 12 else None
    if run and not last:                                 # the snare is where the tune has it: 2, 6, 10, 14
        fill = b + 1 in SECT
        for i in range(16):
            if i % 4 == 2: drum(s0 + i, SNARE, 116); drum(s0 + i, CLAP, 84)
            if i in (0, 4, 8, 12) or i in (5, 11): drum(s0 + i, KICK, 118 if i % 4 == 0 else 92)
            if not (fill and i >= 12): drum(s0 + i, (RIDE if solo else HAT) if i % 8 != 7 else OPEN, 82 if i % 2 == 0 else 60)
            if solo and i % 2: drum(s0 + i + .5, TAMB, 58)
        if fill:
            for k, p in enumerate((50, 50, 48, 48, 45, 45, 43, 41)): drum(s0 + 12 + k / 2, p, 88 + k * 4)
    if b in SECT: drum(s0, CRASH, 110)
for st, ln, tok in line(whole(2)):
    p = num(tok)
    if p < 60: continue                                  # the bass has it
    if int(order[st // 16][2][1:]) in range(11, 24):
        if '~' in tok: note('solo', st, .22, p + 14, 96); note('solo', st + .25, ln - .3, p + 12, 100)     # a grace note
        else: note('solo', st, ln - .1, p + 12, 100)
        note('soft', st, ln - .1, p, 90)
    else: note('lead', st, ln - .1, p + 12, 108); note('low', st, ln - .1, p, 96)
END = bars * BAR
setup = b''.join(bytes((0xC0 | c, pr, 0xB0 | c, 7, vo, 0xB0 | c, 10, pa, 0xB0 | c, 91, re_, 0xB0 | c, 93, ch, 0xB0 | c, 11, 127)) for c, pr, vo, pa, re_, ch in INS.values())
setup += bytes((0xB9, 7, 112, 0xB9, 91, 50)); ev = [(0, -1, -1, setup)] + sorted(ev)
assert max(e[0] for e in ev) < END, 'notes over the end'
out, t = [], 0
i = 0; ev.sort(key=lambda e: e[:3])
while i < len(ev):
    j = i; b = b''
    while j < len(ev) and ev[j][0] == ev[i][0]: b += ev[j][3]; j += 1
    d = ev[i][0] - t; t = ev[i][0]
    pre = []
    while d > 255: pre += [255, 0]; d -= 255
    out += pre + [d]
    chunks = [b[k:k + 254] for k in range(0, len(b), 254)]
    for k, ch in enumerate(chunks): out += ([0] if k else []) + [len(ch)] + list(ch)
    i = j
d = END - t
while d > 254: out += [254, 0]; d -= 254
out += [d, 255]
with open(sys.argv[3], 'w') as f:
    f.write('/* made by tools/mksong.py: do not edit */\n#include "mega.h"\nconst uint8_t %s[%d] = {\n' % (sys.argv[2], len(out)))
    f.writelines(','.join(map(str, out[k:k + 40])) + ',\n' for k in range(0, len(out), 40)); f.write('};\n')
if len(sys.argv) > 4:                                    # 100 ticks a second: 96 a quarter, 0.96 s
    def vl(n): r = [n & 127]; n >>= 7; return bytes([*([(n >> 7 & 127) | 128] if n > 127 else []), *([(n & 127) | 128] if n else []), *r])
    tr = b'\0\xff\x51\x03' + (960000).to_bytes(3, 'big'); t = 0; msgs = []
    k = 0
    while k < len(setup): n = 2 if setup[k] >> 4 in (12, 13) else 3; msgs.append((0, setup[k:k + n])); k += n
    for a, m in msgs + [(e[0], e[3]) for e in ev[1:]]: tr += vl(a - t) + m; t = a
    tr += b'\0\xff\x2f\0'; open(sys.argv[4], 'wb').write(b'MThd\0\0\0\6\0\0\0\1' + (96).to_bytes(2, 'big') + b'MTrk' + len(tr).to_bytes(4, 'big') + tr)
print('%s: %d bytes, %.1f s, %d events' % (sys.argv[2], len(out), END / 100, len(ev)))
