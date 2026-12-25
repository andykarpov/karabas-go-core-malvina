#!/usr/bin/env python3
"""A song of the megademo: the tune by steps (music/*.txt) and the arrangement for the SAM2695 (here) -> MIDI bytes by
ticks of 10 ms.   mksong.py music/part1.txt song1 art/song1.c [out.mid]"""
import re, sys
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}; SONG = sys.argv[2]; T = {'song1': 16, 'song2': 10, 'song3': 12, 'song4': 12, 'song5': 10, 'song6': 14, 'song7': 14, 'song8': 12}[SONG]; BAR = 16 * T
def num(s): return N[s[0]] + ('#' in s) + 12 * (int(re.search(r'\d', s).group()) + 1)
#       channel, program, volume, pan, reverb, chorus
INS = {'bass': (0, 38, 112, 64, 8, 0), 'pluck': (1, 28, 74, 40, 40, 0), 'gtr': (2, 30, 66, 84, 40, 20), 'lead': (3, 81, 78, 60, 86, 44), 'low': (4, 80, 58, 76, 70, 40),
       'solo': (5, 80, 80, 64, 90, 60), 'soft': (6, 82, 62, 50, 90, 40), 'pad': (7, 89, 78, 64, 90, 60), 'str': (8, 50, 60, 90, 90, 40), 'rev': (10, 119, 96, 64, 60, 0)}
if SONG == 'song2':
    INS = {'bass': (0, 38, 112, 64, 6, 0), 'arp': (1, 90, 66, 36, 60, 40), 'echo': (2, 90, 44, 92, 80, 40), 'lead': (3, 80, 84, 64, 80, 50), 'warm': (4, 82, 62, 56, 90, 40),
           'stab': (5, 62, 78, 72, 50, 20), 'pad': (6, 89, 72, 64, 90, 60), 'glass': (7, 98, 84, 76, 110, 40), 'star': (8, 14, 56, 48, 110, 0), 'rev': (10, 119, 90, 64, 60, 0)}
if SONG == 'song3':
    INS = {'bass': (0, 39, 108, 64, 6, 0), 'arp': (1, 98, 84, 44, 90, 50), 'gate': (2, 90, 60, 88, 50, 30), 'lead': (3, 81, 74, 60, 84, 50), 'high': (4, 80, 50, 70, 90, 60),
           'harm': (5, 80, 62, 40, 80, 50), 'pad': (6, 89, 76, 64, 90, 60), 'str': (7, 50, 58, 84, 90, 40), 'buzz': (8, 38, 92, 64, 30, 30), 'rev': (10, 119, 92, 64, 60, 0)}
if SONG == 'song4':
    INS = {'bass': (0, 38, 110, 64, 6, 0), 'oct': (1, 39, 72, 64, 20, 20), 'gate': (2, 90, 74, 40, 50, 40), 'lead': (3, 81, 80, 60, 84, 50), 'high': (4, 80, 52, 74, 90, 60),
           'buzz': (5, 81, 86, 52, 50, 40), 'fifth': (6, 87, 54, 82, 60, 40), 'pad': (7, 89, 78, 64, 90, 60), 'glass': (8, 98, 72, 92, 100, 50), 'rev': (10, 119, 88, 64, 60, 0)}
if SONG == 'song5':
    INS = {'bass': (0, 38, 112, 64, 6, 0), 'gate': (1, 90, 66, 88, 50, 40), 'hook': (2, 80, 72, 40, 80, 50), 'lead': (3, 81, 78, 60, 86, 50), 'high': (4, 80, 46, 76, 96, 60),
           'buzz': (5, 81, 88, 50, 40, 40), 'fifth': (6, 87, 58, 80, 50, 40), 'pad': (7, 89, 78, 64, 96, 60), 'glass': (8, 98, 66, 96, 110, 50), 'rev': (10, 119, 90, 64, 60, 0)}
if SONG == 'song6':
    INS = {'bass': (0, 38, 110, 64, 6, 0), 'sub': (1, 39, 78, 64, 10, 0), 'arp': (2, 90, 58, 34, 70, 50), 'lead': (3, 81, 78, 60, 86, 50), 'high': (4, 80, 48, 76, 96, 60),
           'buzz': (5, 81, 84, 48, 46, 40), 'power': (6, 90, 80, 78, 56, 50), 'pad': (7, 89, 80, 64, 96, 60), 'glass': (8, 98, 70, 94, 110, 50), 'rev': (10, 119, 90, 64, 60, 0)}
if SONG == 'song7':
    INS = {'bass': (0, 38, 112, 64, 6, 0), 'oct': (1, 39, 70, 70, 16, 10), 'stab': (2, 62, 74, 40, 56, 30), 'lead': (3, 81, 78, 60, 86, 50), 'high': (4, 80, 48, 76, 96, 60),
           'riff': (5, 80, 78, 50, 56, 44), 'five': (6, 90, 74, 80, 60, 50), 'pad': (7, 89, 78, 64, 96, 60), 'arp': (8, 98, 70, 92, 104, 50), 'rev': (10, 119, 90, 64, 60, 0)}
if SONG == 'song8':
    INS = {'bass': (0, 38, 112, 64, 6, 0), 'sub': (1, 39, 74, 64, 10, 0), 'gate': (2, 90, 68, 40, 56, 50), 'lead': (3, 81, 80, 60, 90, 54), 'high': (4, 80, 54, 74, 100, 60),
           'riff': (5, 81, 82, 50, 60, 44), 'five': (6, 80, 60, 82, 70, 50), 'pad': (7, 89, 82, 64, 100, 60), 'arp': (8, 98, 70, 92, 110, 50), 'str': (9 + 2, 50, 62, 70, 100, 50), 'rev': (10, 119, 90, 64, 60, 0)}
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
def song3():
    CH = {'F': (53, 56, 60), 'G#': (56, 60, 63), 'G#m': (56, 59, 63), 'B': (54, 59, 63), 'A#': (53, 58, 61), 'C#': (56, 61, 65), 'C': (55, 60, 64)}
    BUZZ = {'F3': 'F', 'G#3': 'G#', 'A#3': 'A#', 'C4': 'C'}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; full = b >= 4; run = '*' in pat[g][0]; brk = g in ('B17', 'B18'); climb = int(a[1:]) >= 10; nxt = order[(b + 1) % bars][1]
        new = b in (4, 12, 20, 28, 36, 44, 52, 60, 68, 76, 84, 92, 100, 108, 112); snares = sum(t[-1] == 's' for t in pat[a]); fill = snares > 2
        for i, tok in enumerate(pat[a]):
            hit = tok[-1] in 'ks'
            if tok[-1] == 's': drum(s0 + i, SNARE, 118); drum(s0 + i, CLAP, 86)
            if tok[-1] == 'k': drum(s0 + i, KICK, 120)
            if climb and tok[-1] != 's': continue
            note('bass', s0 + i, .85, num(tok), 114 if i % 4 == 0 else 98)
            if full and not climb and i in (6, 10) and not fill: drum(s0 + i, KICK, 96)
        for i, ln, tok in line(pat[a]) if climb else []:     # the climb: the second voice an octave higher, the bass on the root
            if tok[-1] != 's': note('harm', s0 + i, ln - .15, num(tok), 92)
        if climb:
            r = num({'F': 'F1', 'G#': 'G#1', 'A#': 'A#1', 'C#': 'C#2'}[pat[c][8]])
            for i in range(0, 16, 2):
                if i < 13 or a != 'A15': note('buzz', s0 + i, 1.6, r + (12 if i % 4 == 2 else 0), 90 + b - 76)
            for i in range(0, 16, 4): drum(s0 + i, KICK, 112)
            if b >= 80:
                for i in range(16): drum(s0 + i, SNARE, 40 + (b - 80) * 16 + i) if a != 'A15' or i < 13 else None
        for i, tok in enumerate(pat[g]):
            if tok in 'tT': drum(s0 + i, 45 if tok == 't' else 41, 100)
            if tok[-1] == '*': note('arp', s0 + i, .9, num(tok), 100 if i % 4 == 0 else 84)
            if tok[-1] == '!': note('buzz', s0 + i, .7, num(tok) - 12, 112 if i % 2 == 0 else 90); note('gate', s0 + i, .5, num(tok) + 12, 84) if i % 4 in (0, 3) else None
        seg = []                                             # the chords: where the root changes a new one begins
        for i in range(16):
            r = BUZZ[pat[g][i][:-1]] if brk else 'G#m' if a == 'A5' and pat[c][i] == 'G#' else pat[c][i]
            if not seg or seg[-1][2] != r: seg.append([i, 0, r])
            seg[-1][1] += 1
        for i, ln, r in seg:
            for p in CH[r]:
                note('pad', s0 + i, ln - .3, p, 78 if b >= 4 else 60 + b * 5); note('str', s0 + i, ln - .3, p + 12, 70) if b >= 20 and not run else None
                if full and not brk and not climb:
                    for k in (2, 5, 8, 11, 14): note('gate', s0 + k, .7, p + 12, 82) if i <= k < i + ln else None
        if full and not climb:
            for i in range(16):
                if fill and i >= 12: continue
                if i % 4 == 2: drum(s0 + i, OPEN, 74)
                elif i % 2 == 0 or run: drum(s0 + i, RIDE if brk else HAT, 82 if i % 4 == 0 else 54)
        elif b in (2, 3):
            for i in range(0, 16, 2): drum(s0 + i, HAT, 40 + (b - 2) * 20 + i)
        if new: drum(s0, CRASH, 112)
        if b in (3, 43, 75, 83, 91, 119): note('rev', s0 + 8, 7.5, 60, 100)
    whole_lead = [t if t in '.-' or t[-1] not in '*!tT' else '.' for t in whole(1)]
    for st, ln, tok in line(whole_lead): note('lead', st, ln - .12, num(tok), 104); note('high', st, ln - .12, num(tok) + 12, 84)
def song4():                                             # the sun goes down, machines play: the chords struck 3 3 3 3 2 2, a straight kick
    CH = {'D': (57, 62, 66), 'G': (55, 59, 62), 'A': (57, 61, 64), 'd': (54, 57, 62)}; ROOT = {'D': 38, 'G': 43, 'A': 45, 'd': 38}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; part = b // 8; fill = 't' in pat[g]; night = part == 4; full = b >= 8 and not night; at = []
        for i, ln, tok in line(pat[c]): at += [tok] * ln
        for i, tok in enumerate(pat[a]):
            if tok == '.': continue
            note('bass', s0 + i, .85, num(tok), 116 if i % 4 == 0 else 100)
            if b >= 4 and not night and tok[-1] == 'k' and i % 4: drum(s0 + i, KICK, 98)
        if b >= 4:                                           # the kick on every beat, the clap on two and four; at night only half of it
            for i in (0, 8) if night or b < 8 else (0, 4, 8, 12): drum(s0 + i, KICK, 118)
            for i in (4, 12):
                if not (fill and i > 7): drum(s0 + i, SNARE, 116 if full else 96); drum(s0 + i, CLAP, 92 if full else 60)
        if full:                                             # the octaves between the bass notes
            for i in range(0, 16, 2): note('oct', s0 + i + 1, .7, ROOT[at[i]] + 12, 92)
        for i, ln, tok in line(pat[c]):
            for p in CH[tok]:
                note('gate', s0 + i, ln * .45, p + 12, (98 if i % 6 == 0 else 84) if b >= 4 else 60 + b * 6)
            if i in (0, 9):
                for p in CH[tok]: note('pad', s0 + i, (9 if i == 0 else 7) - .3, p, 84 if night else 74); note('pad', s0 + i, (9 if i == 0 else 7) - .3, p + 12, 60) if b >= 16 else None
        if b >= 16:                                          # crystal runs up and down the chord; alone in the night
            for i in range(16) if night or part in (6, 7) else range(0, 16, 2):
                note('glass', s0 + i, .9, CH[at[i]][(0, 1, 2, 1)[i % 4]] + (24 if i % 8 < 4 else 36), (92 if i % 4 == 0 else 74) if night else 70)
        for i in range(16):
            if b < 4 or (fill and i > 7): continue
            if i % 4 == 2: drum(s0 + i, OPEN if full else HAT, 78 if full else 60)
            elif full or i % 2 == 0: drum(s0 + i, HAT, 74 if i % 4 == 0 else 48)
        if b in (2, 3):
            for i in range(0, 16, 2): drum(s0 + i, HAT, 34 + (b - 2) * 20 + i)
        if fill:
            for k in range(8): drum(s0 + 8 + k, (50, 50, 48, 48, 45, 45, 43, 41)[k], 96 + k * 3); drum(s0 + 8 + k, SNARE, 50 + k * 8)
        if b % 8 == 0 and b: drum(s0, CRASH, 108)
        if b in (3, 7, 39, 47, 63, 71): note('rev', s0 + 8, 7.5, 60, 100)
        for i, tok in enumerate(pat[g]):
            if tok[-1] == '!':                               # the voice that buzzed on the AY's envelope: a saw with its octave and fifth
                p = num(tok); v = 112 if i % 4 == 0 else 98
                note('buzz', s0 + i, .75, p, v); note('buzz', s0 + i, .75, p + 12, v - 14); note('fifth', s0 + i, .75, p + 12, v - 10)
    melody = [t if t in '.-' or t[-1] not in '!t' else '.' for t in whole(1)]
    for st, ln, tok in line(melody):
        p = num(tok); v = 108 if st % 4 == 0 else 98
        note('lead', st, ln - .12, p + 12, v); note('high', st, ln - .12, p + 24, v - 16)
        if ln >= 4:                                          # its echo while it holds
            for k in (1, 2): note('glass', st + 3 * k, .9, p + 24, 78 - k * 20) if 3 * k < ln else None
def song5():                                             # a wet street at night: a low engine that never stops, neon over it
    ROOT = {'A0': (54, 58, 63), 'A1': (54, 58, 61), 'A2': (54, 59, 63), 'A3': (53, 56, 61)}; STRUCK = {'C4': (63, 70, 75), 'C5': (66, 70, 73), 'C6': (63, 66, 71), 'C7': (65, 68, 73)}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; brk = g in ('B22', 'B23', 'B24', 'B25'); riff = g in ('B3', 'B4', 'B5', 'B6'); fall = g == 'B22'; full = b >= 8; song = int(g[1:]) in range(7, 16); rich = c in ('C8', 'C9') and song
        for i, tok in enumerate(pat[a]):
            note('bass', s0 + i, .8, num(tok), 114 if i % 4 == 0 else 96)
            if fall and i > 7: continue
            if tok[-1] == 'k': drum(s0 + i, KICK, 120 if b >= 2 else 104)
            if tok[-1] == 's' and b >= 2: drum(s0 + i, SNARE, 112 if full else 92); drum(s0 + i, CLAP, 88 if full else 50)
        for p in ROOT[a]: note('pad', s0, 15.6, p, 76 if b >= 4 else 56 + b * 5); note('pad', s0, 15.6, p + 12, 62) if rich or brk else None
        if c in STRUCK or c == 'C0':                         # what is struck, 3 3 3 3 2 2: bare fifths, or the chord
            for i, ln, tok in line(pat[c]):
                for p in STRUCK.get(c) or ((68, 75) if tok[0] == 'G' else (66, 73)): note('gate', s0 + i, ln * .5, p, (100 if i in (0, 9) else 86) if full else 70 + b * 3)
        for i, ln, tok in line(pat[g]) + (line(pat[c]) if c in ('C8', 'C9', 'C10') and song or fall else []):
            if tok[-1] == '*':                               # the hook slides in from a fourth below, softly; its echo a step later
                p = num(tok); note('hook', s0 + i, .3, p - 2, 70); note('hook', s0 + i + .33, ln - .5, p, 100); note('glass', s0 + i + 1, ln - 1.3, p + 12, 62)
            elif tok[-1] == '!':
                p = num(tok); v = 110 if i % 4 == 0 else 98
                note('buzz', s0 + i, .8, p, v); note('buzz', s0 + i, .8, p + 12, v - 14); note('fifth', s0 + i, .8, p + 12, v - 10)
        for i in range(16):
            if fall and i > 7: continue
            if b >= 4 and i % 4 == 2: drum(s0 + i, OPEN if full else HAT, 76 if full else 58)
            elif full: drum(s0 + i, RIDE if brk and i % 4 == 0 else HAT, 70 if i % 4 == 0 else 42)
        if rich or brk:                                      # crystal runs over the last verse and the break
            for i in range(0, 8 if fall else 16, 1 if rich else 2): note('glass', s0 + i, .9, ROOT[a][(0, 1, 2, 1)[i % 4]] + (24 if i % 8 < 4 else 12), 60 if i % 4 else 74) if c != 'C10' or i % 2 == 0 else None
        if fall:
            for k in range(6): drum(s0 + 8 + k, (50, 48, 48, 45, 43, 41)[k], 98 + k * 4); drum(s0 + 8 + k, SNARE, 52 + k * 9)
            drum(s0 + 14, KICK, 116); drum(s0 + 14, SNARE, 110)
        if b % 8 == 0 and b: drum(s0, CRASH, 106)
        if b in (7, 23, 47, 71, 95, 111): note('rev', s0 + 8, 7.5, 60, 96)
    melody = [t if t in '.-' or t[-1] not in '!t*' else '.' for t in whole(1)]
    gone = False                                             # a '-' after what is not the tune's is silence
    for i, t in enumerate(melody): gone = t == '.' or (gone and t == '-'); melody[i] = '.' if gone else t
    for st, ln, tok in line(melody):
        p = num(tok); v = 106 if st % 4 == 0 else 98
        note('lead', st, ln - .12, p, v); note('high', st, ln - .12, p + 12, v - 14)
        if ln >= 6:
            for k in (1, 2): note('glass', st + 3 * k - .5, .4, p + 12, 74 - k * 16) if 3 * k < ln else None
def song6():                                             # an endless board: a broken beat, crystals that never stand still, a voice over them
    TRIAD = {'A0': (59, 62, 66), 'A1': (57, 61, 66), 'A2': (59, 64, 67), 'A3': (57, 61, 66)}; OPENS = {'A0': (59, 66, 71), 'A1': (61, 66, 73), 'A2': (59, 64, 71), 'A3': (61, 66, 70)}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; n = int(g[1:]); riff = 1 <= n <= 4; power = 5 <= n <= 8; song = 9 <= n <= 16; run = 17 <= n <= 20; full = b >= 8; last = b % 8 == 7; end = n == 20
        for i, tok in enumerate(pat[a]):
            k = tok[-1]
            if tok[0] != '.': p = num(tok); note('bass', s0 + i, .8, p, 114 if i % 4 == 0 else 98); note('sub', s0 + i, .7, p + 12, 70 if i % 2 else 84) if power or run else None
            if b < 2 and k != 'k': continue
            if k == 'k': drum(s0 + i, KICK, 120)
            if k == 's' and (i in (4, 12) or full): drum(s0 + i, SNARE, 114 if i in (4, 12) else 74); drum(s0 + i, CLAP, 84) if i in (4, 12) and full else None
            if k == 'h': drum(s0 + i, OPEN, 74)
        if full:
            for i in range(16): drum(s0 + i, RIDE if (power or run) and i % 4 == 0 else HAT, 66 if i % 4 == 0 else 48 if i % 2 == 0 else 36)
            for i in (6, 11): drum(s0 + i, KICK, 92)
        chord = OPENS[a] if c in ('C3', 'C4', 'C5', 'C6', 'C7') else TRIAD[a]
        for p in chord: note('pad', s0, 15.7, p, 70 if full else 48 + b * 3); note('pad', s0, 15.7, p + 12, 54) if song or run else None
        if c[1] in '012':                                    # the chord, a note a step, up and down
            for i in range(16):
                p = chord[(0, 1, 2, 1, 2, 0, 1, 2)[i % 8]] + (24 if i % 8 >= 5 else 12); v = 84 if i % 4 == 0 else 66
                note('arp', s0 + i, .75, p, v if b >= 4 or run else v - 14)
                if b % 2 == 0 or full: note('glass', s0 + i + .5, .45, p + 12, 40) if i % 2 else None
        else:                                                # the drone and its trembling fifth
            p = num(pat[c][0]); hold = 15.7
            note('high', s0, hold, p + (0 if p >= 72 else 12), 60); note('arp', s0, hold, p, 72)
            for i in range(0, 16, 2): note('glass', s0 + i, 1.6, chord[(0, 2, 1, 2)[i // 2 % 4]] + 24, 62 if i % 8 == 0 else 50)
        for i, ln, tok in line(pat[g]):
            p = num(tok)
            if tok[-1] == '!': v = 108 if i % 4 == 0 else 94; note('buzz', s0 + i, .85, p, v); note('buzz', s0 + i, .85, p + 12, v - 18)
            if tok[-1] == '&':
                for q in (p, p + 7, p + 12): note('power', s0 + i, ln * .8, q, 104 if i in (0, 7, 12) else 90)
                note('buzz', s0 + i, ln * .8, p, 80)
        if last and b < 71:
            for k, p in enumerate((50, 48, 45, 43)): drum(s0 + 14 + k / 2, p, 92 + k * 6)
        if end:
            for i in range(8): drum(s0 + 8 + i, SNARE, 46 + i * 8)
        if b % 8 == 0 and b: drum(s0, CRASH, 104)
        if b in (7, 15, 23, 31, 39, 47, 55, 63): note('rev', s0 + 10, 5.5, 60, 92)
    melody = [t if t in '.-' or t[-1] not in '!&' else '.' for t in whole(1)]; gone = False
    for i, t in enumerate(melody): gone = t == '.' or (gone and t == '-'); melody[i] = '.' if gone else t
    for st, ln, tok in line(melody):
        p = num(tok); v = 106 if st % 4 == 0 else 98; note('lead', st, ln - .12, p + 12, v); note('high', st, ln - .12, p + 24, v - 34)
        if ln >= 4:
            for k in (1, 2): note('glass', st + 3 * k - .5, .4, p + 12, 72 - k * 16) if 3 * k < ln else None
def song7():                                             # the ball game goes on: a disco of machines, the octaves of the bass under everything
    CH = {'C0': (58, 61, 65), 'C1': (58, 61, 65), 'C2': (56, 61, 65), 'C3': (58, 63, 67), 'C4': (58, 61, 65), 'C5': (58, 61, 66), 'C6': (60, 63, 68), 'C9': (58, 61, 65), 'C10': (56, 61, 65), 'C11': (58, 63, 67), 'C12': (58, 61, 65)}
    COWBELL = 56
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; n = int(g[1:]); stab = c == 'C0'; brk = a == 'A8'; riff = 1 <= n <= 4; glide = 5 <= n <= 8; song = 9 <= n <= 16; five = n >= 17; full = b >= 12 and not brk and not stab; ch = CH[c]
        for i, tok in enumerate(pat[a]):
            k = tok[-1]
            if tok[0] not in '.-': p = num(tok); note('bass', s0 + i, .8, p, 114 if i % 4 == 0 else 98); note('oct', s0 + i, .5, p + 12, 84 if i % 4 == 2 else 64) if full else None
            if k == 'k' or (full and i in (4, 12)): drum(s0 + i, KICK, 120 if b >= 4 or i == 0 else 108)
            if k == 's' and (b >= 4 or i > 11): drum(s0 + i, SNARE, 112 if i in (4, 12) else 84); drum(s0 + i, CLAP, 86) if i in (4, 12) and full else None
            if k == 't': drum(s0 + i, 45, 112)
        if brk:                                              # no drums, no bass: the chord and what trembles over it, then the drums run in
            for i, ln, tok in line(pat[c]):
                for p in ch: note('five', s0 + i, ln * .85, p + 12, 88 if ln < 3 else 74)
            for i in range(16): note('arp', s0 + i, .9, ch[(0, 1, 2, 1)[i % 4]] + (24 if i % 8 < 4 else 12), 78 if i % 4 == 0 else 60)
            note('bass', s0, 15.6, {'C9': 34, 'C10': 37, 'C11': 39, 'C12': 34}[c], 84)
            for i in range(0, 16, 4): drum(s0 + i, RIDE, 54)
            if b in (99, 103):
                for i in range(8): drum(s0 + 8 + i, SNARE, 46 + i * 8)
        else:
            for i in range(16):
                if stab and a == 'A1' and i > 8: continue
                if i % 4 == 2 and b >= 4: drum(s0 + i, OPEN, 76 if full else 60)
                elif full or (b >= 2 and i % 2 == 0): drum(s0 + i, HAT, 60 if i % 4 == 0 else 38)
            if riff or five:
                for i in (3, 6, 11, 14): drum(s0 + i, COWBELL, 46)
        for p in ch: note('pad', s0, 15.7, p, 72 if b >= 4 else 50 + b * 5); note('pad', s0, 15.7, p + 12, 56) if song or brk else None
        if stab:                                             # what is struck in the entry
            for i, ln, tok in line(pat[c]):
                for p in ((65, 70, 73) if tok[0] == 'A' else (60, 65, 68)): note('stab', s0 + i, .55, p, 104 if i in (0, 8, 14) else 88)
        elif not brk:                                        # the chord, a note a step, over two octaves; more of it when nothing is sung
            for i in range(16):
                p = ch[(0, 2, 1, 2, 0, 1, 2, 1)[i % 8]] + (12, 24, 12, 24)[i % 4]
                if n == 0 or i % 2 == 0 or song: note('arp', s0 + i, .7, p, (82 if i % 4 == 0 else 62) if n == 0 else 56)
            if (n == 0 or song) and b >= 8:
                for i in (3, 6, 11, 14):
                    for p in ch: note('stab', s0 + i, .4, p + 12 if p < 60 else p, 62)
        for i, ln, tok in line(pat[g]):
            p = num(tok)
            if tok[-1] == '!': v = 108 if i % 4 == 0 else 94; note('riff', s0 + i, min(ln, 2) * .8, p, v); note('five', s0 + i, min(ln, 2) * .8, p + 12 if p < 73 else p, v - 26)
            if tok[-1] == '&':
                v = 108 if i % 4 == 0 else 96
                for q in (p, p - 7): note('five', s0 + i, ln * .82, q, v)
                note('riff', s0 + i, ln * .82, p, v - 12)
            if tok[-1] == '~':
                v = 106 if i in (0, 4, 7) else 92; low = p < 60; hold = min(ln, 1.6)
                note('riff', s0 + i, .8 if i < 7 else hold if i == 7 else ln * .9, p, v - (18 if low else 0))
                if not low: note('arp', s0 + i + .5, .4, p + 12 if p < 80 else p, 60)
                if i == 11:                                  # up into it, by the notes of the scale: an octave in two steps
                    run = [q for q in range(p - 11, p) if q % 12 in (10, 1, 3, 5, 8)]
                    for k, q in enumerate(run): note('riff', s0 + 11 - (len(run) - k) * .4, .36, q, 62 + k * 7)
                    note('high', s0 + 11, ln * .9, p, 84)
        if b % 8 == 7 and full:
            for k, p in enumerate((50, 48, 45, 43)): drum(s0 + 14 + k / 2, p, 90 + k * 6)
        if b in (4, 12, 20, 28, 36, 44, 52, 60, 68, 80, 88, 96, 104): drum(s0, CRASH, 104)
        if b in (11, 27, 43, 59, 79, 95): note('rev', s0 + 10, 5.5, 60, 92)
    melody = [t if t in '.-' or t[-1] not in '!&~' else '.' for t in whole(1)]; gone = False
    for i, t in enumerate(melody): gone = t == '.' or (gone and t == '-'); melody[i] = '.' if gone else t
    for st, ln, tok in line(melody):
        p = num(tok); v = 106 if st % 4 == 0 else 98; p += 12 if p < 60 else 0; note('lead', st, ln - .12, p, v); note('high', st, ln - .12, p + 12, v - 32)
        if ln >= 4:
            for k in (1, 2): note('riff', st + 3 * k - .5, .4, p, 58 - k * 14) if 3 * k < ln else None
def song8():                                             # the last one: a wide farewell on a straight kick, the pad breathes between its beats
    CH = {('A0', 'C0'): (61, 64, 68), ('A1', 'C1'): (61, 64, 68), ('A0', 'C2'): (59, 63, 66), ('A1', 'C3'): (59, 63, 66), ('A2', 'C4'): (57, 61, 64), ('A3', 'C5'): (57, 61, 64), ('A4', 'C2'): (59, 63, 66), ('A5', 'C3'): (59, 63, 66)}
    for b, (a, g, c) in enumerate(order):
        s0 = b * 16; n = int(g[1:]); riff = n == 1; song = n > 1; ch = CH[a, c]; full = b >= 8; high = 32 <= b < 48; out = b >= 52; last = b % 8 == 7
        for i, ln, tok in line(pat[a]):
            p = num(tok); note('bass', s0 + i, min(ln, 1.6) * .85, p, 114 if i % 4 == 0 else 98)
            if tok[-1] == 'k' and i or tok[-1] == 'k' and not full: drum(s0 + i, KICK, 96 if i else 112)
            if tok[-1] == 's': drum(s0 + i, SNARE, (108 if full else 80)); drum(s0 + i, CLAP, 90) if full else None
        root = num(pat[a][0])
        if full and not out:
            for i in range(0, 16, 4): drum(s0 + i, KICK, 120)
            for i in range(16):
                if i % 4 == 2: note('sub', s0 + i, .9, root + 12, 92); drum(s0 + i, OPEN, 80)
                elif i % 4 == 3: note('sub', s0 + i, .7, root + 12, 70); drum(s0 + i, HAT, 40)
                else: drum(s0 + i, HAT, 54 if i % 4 == 0 else 36)
        elif b >= 4 or out:
            for i in range(0, 16, 2): drum(s0 + i, HAT, 56 if i % 4 == 2 else 38)
        if b % 2 == 0 or not song:
            for p in ch: note('pad', s0, 15.7 if not song else 31.4, p, 78 if full else 58 + b * 2)
        if song or b < 8:
            for p in (ch[0] + 12, ch[2] + 12) if song else (ch[0] + 12,): note('str', s0, 15.6, p, 64 if song else 50 + b * 2)
        if full:                                             # the pad breathes: silent on the beat
            for i in range(16):
                if i % 4 and (i % 4 != 1 or high):
                    for p in ch: note('gate', s0 + i, .55, p, {1: 52, 2: 86, 3: 68}[i % 4]) if not riff or i % 4 == 2 else None
        for i in range(16):                                  # crystals over three octaves, as the chord ran there
            if (b < 8 or high or riff) and (b >= 2 or i % 2 == 0): note('arp', s0 + i, .8, ch[(0, 1, 2, 1, 2, 0, 1, 2)[i % 8]] + (12, 24, 12, 24)[i // 2 % 4], (80 if i % 4 == 0 else 58) - (0 if not riff else 14))
        for i, ln, tok in line(pat[g]):
            if tok[-1] == '!': p = num(tok); v = 108 if i in (0, 4, 7) else 96; note('riff', s0 + i, ln * .8, p - 12, v); note('five', s0 + i, ln * .8, p, v - 16)
        if last and b != 55:
            for i in range(8): drum(s0 + 8 + i, SNARE, 44 + i * 8)
            for k, p in enumerate((50, 48, 45, 43)): drum(s0 + 14 + k / 2, p, 90 + k * 6)
        if b % 8 == 0 and b or b in (20, 28, 36, 44): drum(s0, CRASH, 106 if b % 8 == 0 else 84)
        if b in (7, 15, 31, 47): note('rev', s0 + 8, 7.5, 60, 94)
    melody = [t if t in '.-' or t[-1] != '!' else '.' for t in whole(1)]; gone = False
    for i, t in enumerate(melody): gone = t == '.' or (gone and t == '-'); melody[i] = '.' if gone else t
    for st, ln, tok in line(melody):
        p = num(tok); v = 108 if st % 4 == 0 else 100; note('lead', st, ln - .12, p, v); note('high', st, ln - .12, p + 12, v - (24 if st >= 512 else 36))
        if st >= 512 and ln >= 2: note('five', st, ln - .12, {'C#5': 68, 'G#5': 76, 'B5': 78, 'E5': 73, 'B4': 66, 'F#5': 71, 'C#6': 80, 'G#4': 64}[tok], 74)
        if ln >= 6:
            for k in (1, 2, 3): note('arp', st + 3 * k, .5, p + 12, 74 - k * 14) if 3 * k < ln and st < 512 else None
{'song1': song1, 'song2': song2, 'song3': song3, 'song4': song4, 'song5': song5, 'song6': song6, 'song7': song7, 'song8': song8}[SONG]()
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
