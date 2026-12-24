#!/usr/bin/env python3
"""A song of the megademo: the tune by steps (music/*.txt) and the arrangement for the SAM2695 (here) -> MIDI bytes by
ticks of 10 ms.   mksong.py music/part1.txt song1 art/song1.c [out.mid]"""
import re, sys
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}; SONG = sys.argv[2]; T = {'song1': 16, 'song2': 10}[SONG]; BAR = 16 * T
def num(s): return N[s[0]] + ('#' in s) + 12 * (int(re.search(r'\d', s).group()) + 1)
#       channel, program, volume, pan, reverb, chorus
INS = {'bass': (0, 38, 112, 64, 8, 0), 'pluck': (1, 28, 74, 40, 40, 0), 'gtr': (2, 30, 66, 84, 40, 20), 'lead': (3, 81, 78, 60, 86, 44), 'low': (4, 80, 58, 76, 70, 40),
       'solo': (5, 80, 80, 64, 90, 60), 'soft': (6, 82, 62, 50, 90, 40), 'pad': (7, 89, 78, 64, 90, 60), 'str': (8, 50, 60, 90, 90, 40), 'rev': (10, 119, 96, 64, 60, 0)}
if SONG == 'song2':
    INS = {'bass': (0, 38, 112, 64, 6, 0), 'arp': (1, 90, 66, 36, 60, 40), 'echo': (2, 90, 44, 92, 80, 40), 'lead': (3, 80, 84, 64, 80, 50), 'warm': (4, 82, 62, 56, 90, 40),
           'stab': (5, 62, 78, 72, 50, 20), 'pad': (6, 89, 72, 64, 90, 60), 'glass': (7, 98, 84, 76, 110, 40), 'star': (8, 14, 56, 48, 110, 0), 'rev': (10, 119, 90, 64, 60, 0)}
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
bars = len(order); whole = lambda k: [pat[b[k]][i] for b in order for i in range(16)]
def song1():
    CHORD = {'A0': (56, 59, 63), 'A1': (56, 59, 63), 'A4': (56, 59, 63), 'A2': (56, 61, 64), 'A3': (58, 63, 66)}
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
        else: note('lead', st, ln - .1, p + 12, 98); note('low', st, ln - .1, p, 96)
def song2():
    CHORD = {0: (55, 58, 62), 1: (54, 58, 63), 2: (57, 60, 64), 3: (54, 57, 62)}      # Gm, D#m, Am, D
    TRIAD = {0: (67, 70, 74), 1: (66, 70, 75), 2: (69, 72, 76), 3: (67, 69, 74)}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; h = int(a[1]) % 4; stabs = int(a[1]) > 3; full = b >= 8; crystal = c == 'C20'; fill = b % 8 == 7
        for i, ln, tok in line(pat[g]):
            note('bass', s0 + i, ln * .85, num(tok.rstrip('kst')), 114 if i % 8 == 0 else 98)
            k = tok[-1]
            if k == 'k': drum(s0 + i, KICK, 118)
            if k == 's': drum(s0 + i, SNARE, 116); drum(s0 + i, CLAP, 88)
            if k == 't' and not fill: drum(s0 + i, KICK, 100); drum(s0 + i, 45, 96)
        for i, tok in enumerate(pat[a] if not stabs else []): note('arp', s0 + i, .8, num(tok), 92 if i % 4 == 0 else 76)
        if stabs:
            for i, ln, _ in line(pat[a]):
                for p in (TRIAD[3] if h == 3 and i < 6 else (66, 69, 74) if h == 3 else TRIAD[h]): note('stab', s0 + i, ln * .8, p, 96 if ln == 1 else 106)
        if int(c[1:]) < 5:
            for i, tok in enumerate(pat[c]): note('echo', s0 + i, .8, num(tok), 80) if tok != '.' else None
        for i in range(16):
            if fill and i >= 12: drum(s0 + i, (50, 48, 45, 41)[i - 12], 100 + (i - 12) * 6); continue
            if b >= 4: drum(s0 + i, OPEN if full and i % 4 == 2 else HAT, (84, 46, 70, 46)[i % 4])
        if crystal:
            for i, ln, tok in line(pat[c]): note('glass', s0 + i, ln * .9, num(tok) - 12, 96); note('star', s0 + i, ln * .9, num(tok), 70)
        for p in CHORD[h]: note('pad', s0, 15.6, p, 70 if b >= 4 else 52)
        if b % 8 == 0: drum(s0, CRASH, 108)
        if b in (7, 15, 47): note('rev', s0 + 8, 7.5, 60, 96)
    for st, ln, tok in line([t if int(order[i // 16][2][1:]) in range(5, 20) else '.' for i, t in enumerate(whole(2))]):
        note('lead', st, ln - .15, num(tok), 104); note('warm', st, ln - .15, num(tok) - 12, 88)
{'song1': song1, 'song2': song2}[SONG]()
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
if len(sys.argv) > 4:                                    # 100 ticks a second: 96 of them are 0.96 s, called a quarter
    def vl(n): r = [n & 127]; n >>= 7; return bytes([*([(n >> 7 & 127) | 128] if n > 127 else []), *([(n & 127) | 128] if n else []), *r])
    tr = b'\0\xff\x51\x03' + (960000).to_bytes(3, 'big'); t = 0; msgs = []
    k = 0
    while k < len(setup): n = 2 if setup[k] >> 4 in (12, 13) else 3; msgs.append((0, setup[k:k + n])); k += n
    for a, m in msgs + [(e[0], e[3]) for e in ev[1:]]: tr += vl(a - t) + m; t = a
    tr += b'\0\xff\x2f\0'; open(sys.argv[4], 'wb').write(b'MThd\0\0\0\6\0\0\0\1' + (96).to_bytes(2, 'big') + b'MTrk' + len(tr).to_bytes(4, 'big') + tr)
print('%s: %d bytes, %.1f s, %d events' % (sys.argv[2], len(out), END / 100, len(ev)))
