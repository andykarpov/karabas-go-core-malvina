#!/usr/bin/env python3
"""The demo's music -> art/song.c (MIDI bytes by frames of the screen) and, for the ears on the PC, song.mid.
A sixteenth is 7 frames (129 beats a minute at 60.32 Hz), a bar 112 frames; the parts of the demo are whole bars.
Usage: mksong.py out.c [out.mid]"""
import sys
Q = 7; BAR = 16 * Q; HZ = 40e6 / (1056 * 628)
#        channel: program, volume, pan, reverb, chorus
INS = {'bass': (0, 38, 112, 64, 10, 0), 'sub': (1, 39, 104, 64, 0, 0), 'arp': (2, 81, 70, 40, 60, 40), 'pad': (3, 89, 84, 64, 90, 60),
       'lead': (4, 81, 100, 64, 80, 50), 'brass': (5, 62, 92, 72, 60, 30), 'bell': (6, 14, 92, 64, 100, 0), 'glock': (7, 9, 88, 88, 90, 0),
       'mar': (8, 12, 108, 40, 60, 0), 'str': (10, 50, 80, 64, 90, 40), 'sq': (11, 80, 78, 88, 70, 40), 'tom': (12, 118, 110, 64, 60, 0),
       'rev': (13, 119, 100, 64, 60, 0), 'poly': (14, 90, 80, 64, 70, 50)}
KICK, SNARE, CLAP, HAT, OPEN, CRASH, RIDE, SHAKE, TAMB = 36, 40, 39, 42, 46, 49, 51, 70, 54
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
def note(s):                                             # 'A4', 'F#3'
    n = N[s[0]] + (s[1] == '#') - (s[1] == 'b'); return n + 12 * (int(s[-1]) + 1)
CH = {'Am': 'A C E', 'F': 'F A C', 'C': 'C E G', 'G': 'G B D', 'Dm': 'D F A', 'E': 'E G# B', 'Em': 'E G B', 'Bb': 'Bb D F'}
def tones(c): return [N[x[0]] + x.count('#') - x[1:].count('b') for x in CH[c].split()]

class Sec:
    def __init__(s, bars, key=0): s.bars, s.ev, s.key = bars, [], key
    def msg(s, f, *b): s.ev.append((round(f), len(s.ev), bytes(b)))
    def n(s, ins, bar, st, ln, p, v=100):                # a note: bar, sixteenth, length
        c = INS[ins][0]; p = (note(p) if isinstance(p, str) else p) + s.key; f = (bar * 16 + st) * Q
        s.msg(f, 0x90 | c, p, v); s.ev.append((round(f + ln * Q - 1), -1, bytes((0x90 | c, p, 0))))
    def d(s, bar, st, p, v=100): s.msg((bar * 16 + st) * Q, 0x99, p, v)
    def pump(s, ins, b0, b1):                            # the pads duck under each kick
        for b in range(b0, b1):
            for q in range(4):
                for k, e in ((0, 45), (1, 80), (2, 108), (3, 127)): s.msg((b * 16 + q * 4 + k) * Q, 0xB0 | INS[ins][0], 11, e)
        s.msg(b1 * BAR - 1, 0xB0 | INS[ins][0], 11, 127)
    def mel(s, ins, bar, text, v=104, up=0, leg=.9):     # 'A4:3 C5:3 -:2 ...'
        t = 0
        for w in text.split():
            p, l = w.split(':'); l = float(l)
            if p != '-': s.n(ins, bar, t, l * leg, note(p) + up, v - (0 if t % 4 == 0 else 8))
            t += l
        return t
    def pad(s, ins, bar, c, bars=1, v=78, low=57):
        for x in tones(c):
            p = x + 60
            while p >= low + 12: p -= 12
            s.n(ins, bar, 0, 16 * bars - .3, p, v)
    def bass(s, bar, c, kind='roll', v=108, ins='bass'):
        r = tones(c)[0] + 36
        if r > 43: r -= 12
        if kind == 'roll':
            for st in range(16):
                if st % 4: s.n(ins, bar, st, .8, r + (12 if st % 4 == 2 else 0), v - (12 if st % 2 else 0))
                else: s.n(ins, bar, st, .8, r, v)
        elif kind == 'eight':
            for st in range(0, 16, 2): s.n(ins, bar, st, 1.5, r + (12 if st % 8 == 6 else 0), v - (8 if st % 4 else 0))
        elif kind == 'long': s.n(ins, bar, 0, 10, r, v); s.n(ins, bar, 10, 2.5, r, v - 14); s.n(ins, bar, 13, 2.6, r + 12, v - 16)
        elif kind == 'hop':
            for st, o in ((0, 0), (3, 12), (6, 0), (8, 0), (11, 12), (14, 7)): s.n(ins, bar, st, 1.6, r + o, v - (st % 8 and 8))
    def arp(s, ins, bar, c, pat='0121', oct=5, v=74, step=1, st0=0, st1=16, ln=.8):
        t = sorted(tones(c)); t = t + [x + 12 for x in t] + [x + 24 for x in t]
        for i, st in enumerate(range(st0, st1, step)):
            s.n(ins, bar, st, ln * step, t[int(pat[i % len(pat)])] + 12 * (oct + 1) - 12, v + (10 if st % 4 == 0 else 0))
    def drums(s, bar, kind):
        if 'k' in kind:
            for st in (0, 4, 8, 12): s.d(bar, st, KICK, 118)
        if 'h' in kind:                                  # half time
            s.d(bar, 0, KICK, 116); s.d(bar, 6, KICK, 92); s.d(bar, 8, SNARE, 112); s.d(bar, 8, CLAP, 90)
        if 's' in kind:
            for st in (4, 12): s.d(bar, st, SNARE, 110); s.d(bar, st, CLAP, 92)
        if 'o' in kind:
            for st in (2, 6, 10, 14): s.d(bar, st, OPEN, 78)
        if 'x' in kind:
            for st in range(16):
                if not ('o' in kind and st % 4 == 2): s.d(bar, st, HAT, 74 if st % 2 == 0 else 48)
        if 't' in kind:
            for st in range(0, 16, 2): s.d(bar, st, TAMB, 70 if st % 4 else 88)
        if 'c' in kind: s.d(bar, 0, CRASH, 108)
        if 'f' in kind:                                  # a fill
            for st, p in ((8, 50), (9, 50), (10, 48), (11, 48), (12, 47), (13, 45), (14, 43), (15, 41)): s.d(bar, st, p, 92 + st)
        if 'r' in kind:                                  # a roll
            for st in range(16): s.d(bar, st, SNARE, 50 + st * 4)
            for st in (12.5, 13.5, 14.5, 15.5): s.d(bar, st, SNARE, 104)
    def rise(s, bar): s.n('rev', bar, 0, 15.5, 'C4', 96)

THEME = [('Am', 'A4:3 C5:3 E5:6 D5:2 C5:2'), ('F', 'C5:3 A4:3 F5:6 E5:2 D5:2'), ('C', 'E5:3 G5:3 E5:6 D5:2 C5:2'), ('G', 'D5:3 B4:3 D5:4 E5:2 D5:2 B4:2'),
         ('Am', 'A5:3 G5:3 E5:6 C5:2 E5:2'), ('F', 'F5:3 E5:3 C5:6 A4:2 C5:2'), ('G', 'D5:3 E5:3 G5:6 E5:2 D5:2'), ('Am', 'C5:3 B4:3 A4:8 -:2')]
BRIDGE = [('Dm', 'F5:3 E5:3 D5:6 A4:2 D5:2'), ('Am', 'E5:3 D5:3 C5:6 A4:2 C5:2'), ('F', 'A5:3 G5:3 F5:6 E5:2 F5:2'), ('E', 'E5:3 F5:3 G#5:6 B5:4')]
def theme(s, b, part, lead='lead', full=True, arp=True, bass='roll', harm=None):
    for i, (c, m) in enumerate(part):
        s.mel(lead, b + i, m)
        if harm: s.mel(harm, b + i, m, 78, 12)
        s.pad('pad', b + i, c); s.bass(b + i, c, bass)
        if arp: s.arp('arp', b + i, c, '01232123', 5, 62)
        if full: s.drums(b + i, 'ksox' + ('c' if i == 0 else '') )
    s.pump('pad', b, b + len(part))

def bars():                                              # 28: the raster bars; everything comes in by fours
    s = Sec(28); P = ['Am', 'F', 'C', 'G']
    s.d(0, 0, CRASH, 112)
    for b in range(4): s.bass(b, 'Am' if b < 2 else P[b], 'roll'); s.drums(b, 'x' if b < 2 else 'kx'); s.pad('pad', b, 'Am' if b < 2 else P[b], 1, 60)
    s.rise(3); s.drums(3, 'f')
    for b in range(4, 8): c = P[b - 4]; s.bass(b, c); s.drums(b, 'ksox' + 'c' * (b == 4)); s.pad('pad', b, c); s.arp('arp', b, c, '01232123', 5, 76)
    s.pump('pad', 4, 8)
    theme(s, 8, THEME); s.drums(15, 'f')
    theme(s, 16, BRIDGE); s.drums(19, 'r'); s.rise(19)
    theme(s, 20, THEME, harm='sq'); s.drums(27, 'f')
    for b in range(20, 28, 2): s.mel('brass', b, '-:14 ' + ('E4:1 G4:1'), 84)
    return s
def plasma():                                            # 12: half time, wide
    s = Sec(12); P = ['Am', 'Em', 'F', 'C', 'Dm', 'Am', 'F', 'G', 'Am', 'Em', 'F', 'G']
    M = {4: 'A5:6 G5:2 F5:8', 5: 'E5:10 C5:2 D5:4', 6: 'F5:6 E5:2 C5:8', 7: 'D5:12 E5:4', 8: 'A5:6 B5:2 C6:8', 9: 'B5:10 G5:2 E5:4', 10: 'A5:6 G5:2 F5:4 E5:4', 11: 'G5:8 B5:8'}
    s.d(0, 0, CRASH, 100)
    for b, c in enumerate(P):
        s.pad('str', b, c, 1, 80, 57); s.pad('pad', b, c, 1, 70, 64); s.bass(b, c, 'long', 98, 'sub')
        s.arp('glock', b, c, '0123454321012345', 5, 58 if b < 4 else 48, 1 if b >= 4 else 2)
        if b >= 2: s.drums(b, 'h' + ('x' if b >= 4 else ''))
        if b in M: s.mel('sq', b, M[b], 92)
    s.drums(11, 'f'); s.rise(11)
    return s
def tunnel():                                            # 8: one bass note, the chords climb over it
    s = Sec(8); P = ['Am', 'Am', 'F', 'F', 'G', 'G', 'E', 'E']
    for b, c in enumerate(P):
        s.drums(b, 'kx' + 's' * (b >= 2) + 'o' * (b >= 4) + 'c' * (b % 4 == 0))
        for st in range(16): s.n('bass', b, st, .7, 33 + (12 if st in (3, 6, 10, 13) else 0), 112 if st % 4 == 0 else 92)
        s.pad('poly', b, c, 1, 84, 57 + b // 2 * 2)
        s.arp('arp', b, c, '012345' if b % 2 else '543210', 5 + (b >= 4), 70 + b * 3)
        for st in (0, 3, 6): s.mel('brass', b, '-:%d %s:1.5' % (st, ('A4', 'A4', 'C5', 'C5', 'D5', 'D5', 'E5', 'G#5')[b]), 96) if b >= 4 else None
    s.pump('poly', 0, 8); s.ev = [e for e in s.ev]; s.drums(7, 'r'); s.rise(7)
    return s
def bobs():                                              # 12: three figures, four bars each, a voice more every time
    s = Sec(12); P = ['C', 'G', 'Am', 'F'] * 3
    M = ['G5:2 E5:2 C5:2 E5:2 G5:3 A5:3 G5:2', 'D5:2 G5:2 B4:2 D5:2 G5:3 A5:3 B5:2', 'C6:2 A5:2 E5:2 A5:2 C6:3 B5:3 A5:2', 'A5:3 G5:3 F5:2 E5:2 F5:2 G5:4']
    for b, c in enumerate(P):
        g = b // 4
        s.drums(b, ('k' if not g else 'ks') + 'x' * (g > 0) + 'o' * (g > 1) + 't' + 'c' * (b % 4 == 0))
        s.bass(b, c, 'hop'); s.arp('mar', b, c, '0231423514', 5, 84)
        if g: s.mel('mar' if g == 1 else 'sq', b, M[b % 4], 100); s.pad('poly', b, c, 1, 56 + g * 8)
        if g == 2: s.mel('glock', b, M[b % 4], 84); s.arp('arp', b, c, '012321', 6, 60)
        if b % 4 == 3: s.drums(b, 'f')
    return s
def torus():                                             # 8: stabs, the ring bounces on each half bar
    s = Sec(8); P = ['Am', 'F', 'Dm', 'E', 'Am', 'F', 'G', 'E']
    for b, c in enumerate(P):
        s.drums(b, 'ksx' + 'o' * (b > 3) + 'c' * (b % 4 == 0)); s.bass(b, c)
        for st, l in ((0, 2), (3, 2), (6, 1.5), (10, 2), (13, 2)):
            for x in tones(c): s.n('brass', b, st, l * .8, x + (60 if x < 9 else 48), 98 if st == 0 else 86)
        if b > 3: s.arp('arp', b, c, '01232123', 6, 66); s.mel('lead', b, ('E5:6 C5:4 A4:6', 'F5:6 C5:4 A4:6', 'G5:6 D5:4 B4:6', 'G#5:6 E5:4 B4:6')[b - 4], 92)
        s.pad('pad', b, c, 1, 70)
    s.pump('pad', 0, 8); s.drums(3, 'f'); s.drums(7, 'r'); s.rise(7)
    return s
def logo():                                              # 8: the theme with everything
    s = Sec(8); theme(s, 0, THEME, harm='sq'); s.n('bell', 0, 8, 12, 'A4', 110)         # the portrait lands
    for b, (c, m) in enumerate(THEME): s.pad('str', b, c, 1, 76, 69); s.arp('glock', b, c, '024', 6, 46, 2)
    s.drums(7, 'f')
    return s
def finale():                                            # 31: the names, the New Year (two tones up), the goodbye
    s = Sec(31); P = ['Am', 'F', 'C', 'G']
    s.d(0, 0, CRASH, 96)
    for b in range(4): c = P[b]; s.pad('str', b, c, 1, 78); s.arp('arp', b, c, '01232123', 5, 66); s.bass(b, c, 'long', 96, 'sub'); s.drums(b, 'x' if b > 1 else '')
    s.drums(3, 'f'); theme(s, 4, THEME); s.drums(11, 'f')
    theme(s, 12, BRIDGE, 'sq'); theme(s, 16, BRIDGE[:2] + [('F', 'A5:6 G5:6 F5:4'), ('E', 'E5:8 G#5:8')], 'lead', bass='hop'); s.drums(19, 'r'); s.rise(19)
    s.key = 2
    theme(s, 20, THEME, harm='glock')                    # bells and tambourines: a Happy New Year
    for b, (c, m) in enumerate(THEME):
        s.drums(20 + b, 't'); s.pad('str', 20 + b, c, 1, 80, 69)
        for k, x in enumerate(tones(c)): s.n('bell', 20 + b, k * 4, 4, x + 60, 96 - k * 8)
    s.drums(27, 'f')
    for b, c in ((28, 'F'), (29, 'G')): s.pad('str', b, c, 1, 84); s.pad('pad', b, c); s.bass(b, c, 'long', 98, 'sub'); s.arp('glock', b, c, '012345', 5, 60, 2); s.drums(b, 'h')
    s.mel('lead', 28, 'C5:6 D5:2 F5:8 E5:6 D5:2 B4:8', 92)
    s.d(30, 0, CRASH, 104); s.n('sub', 30, 0, 15, 33, 100)
    for p in ('A3', 'E4', 'A4', 'C#5', 'E5'): s.n('str', 30, 0, 15, p, 84); s.n('pad', 30, 0, 15, p, 70)
    for k, p in enumerate(('A5', 'C#6', 'E6', 'A6')): s.n('glock', 30, k * 2, 6, p, 78)
    return s
SONG = [bars(), plasma(), tunnel(), bobs(), torus(), logo(), finale()]
# the bobs' secret: a note at each turn of the screens, slower and slower
TURN = [note(x) for x in 'A5 G5 E5 C5 F5 E5 C5 A4 E5 D5 B4 G4 C5 B4 A4 E4 F4 E4 D4 C4 B3 A3 E3 A2'.split()]

ORDER = [9, 0, 1, 5, 4, 8, 11, 2, 6, 7, 14, 3, 10, 12, 13]    # who may not wait: the drums, the bass, the tune
def rows(s):
    end = s.bars * BAR; by = {}
    def key(e):                                          # in a frame: CC 11 last, a channel's note-offs before its notes
        b = e[2]; return (b[0] >> 4 == 11, ORDER.index(b[0] & 15), b[-1] != 0, e[1])
    for e in s.ev:
        assert 0 <= e[0], e
        by.setdefault(min(e[0] + (e[2][0] >> 4 == 11 and e[0] % BAR > 0), end - 5), []).append(e)   # the last 5 frames: all has gone out
    return end, {f: [e[2] for e in sorted(v, key=key)] for f, v in by.items()}
def lag(by, who=None):                                   # frames the last byte of a frame's notes waits: at most 16 go out in a frame
    q = worst = 0
    for f in range(max(by) + 1):
        for b in by.get(f, []):
            q += len(b)
            if b[0] >> 4 == 9 and b[2] and (who is None or b[0] & 15 in who): worst = max(worst, (q - 1) // 16)
        q = max(0, q - 16)
    return worst, q
data, at, stream = [], [], []
for s in SONG:                                           # wait, count, bytes, wait, count, bytes .. wait, 255
    end, by = rows(s); at.append(len(data)); t = 0
    for f in sorted(by):
        b = b''.join(by[f]); stream.append(b)
        while f - t > 255: data += [255, 0]; t += 255
        assert len(b) < 255, len(b)
        data += [f - t, len(b)] + list(b); t = f
    data += [end - 1 - t, 255]; assert end - t < 256       # (at the part's last frame)
setup = []
for c, p, v, pan, r, ch in INS.values(): setup += [0xC0 | c, p, 0xB0 | c, 7, v, 0xB0 | c, 10, pan, 0xB0 | c, 91, r, 0xB0 | c, 93, ch]
setup += [0xB9, 7, 112, 0xB9, 91, 50]
if __name__ == '__main__':
    names = ['BARS', 'PLASMA', 'TUNNEL', 'BOBS', 'TORUS', 'LOGO', 'FINALE']
    with open(sys.argv[1], 'w') as f:
        f.write('/* made by tools/mksong.py: do not edit */\n#include "song.h"\n')
        for ty, n, d in (('uint8_t', 'song', data), ('uint16_t', 'song_at', at), ('uint8_t', 'song_setup', setup), ('uint8_t', 'song_turn', TURN)):
            f.write('const %s %s[%d] = {\n' % (ty, n, len(d)))
            for i in range(0, len(d), 32): f.write(','.join(map(str, d[i:i + 32])) + ',\n')
            f.write('};\n')
    with open(sys.argv[1][:-1] + 'h', 'w') as f:
        f.write('/* made by tools/mksong.py: do not edit. The parts last as long as their music: frames */\n#ifndef SONG_H\n#define SONG_H\n#include <stdint.h>\n')
        for k, (n, s) in enumerate(zip(names, SONG)): f.write('#define SONG_%s %d\n#define %s_FRAMES %d\n' % (n, k, n, s.bars * BAR))
        f.write('#define song_setup_n %d\nextern const uint8_t song[], song_setup[], song_turn[];\nextern const uint16_t song_at[];\n#endif\n' % len(setup))
    print('bytes', len(data), 'bars', [s.bars for s in SONG], '; frames late: drums, bass', [lag(rows(s)[1], (9, 0, 1))[0] for s in SONG], 'anything', [lag(rows(s)[1])[0] for s in SONG], 'left at the end', [lag(rows(s)[1])[1] for s in SONG])
    if len(sys.argv) > 3: open(sys.argv[3], 'wb').write(bytes(setup) + b''.join(stream))     # what the port must send (tests/song.sh)
    if len(sys.argv) > 2:
        i, t, ev = 0, 60, []
        while i < len(setup): n = 2 if setup[i] >> 4 == 0xC else 3; ev.append((0, bytes(setup[i:i + n]))); i += n
        for k, s in enumerate(SONG):
            end, by = rows(s)
            for f in sorted(by): ev += [(t + f, b) for b in by[f]]
            t += end
            if k == 3:
                n = 2
                for p in TURN:
                    ev += [(t, bytes((0x98, p, 100))), (t, bytes((0x96, p, 60))), (t + n, bytes((0x98, p, 0))), (t + n, bytes((0x96, p, 0)))]; t += n
                    if n < 25: n += 1 + n // 8
                t += 60
        trk, last = bytearray(b'\x00\xff\x51\x03' + round(Q * 4 / HZ * 1e6).to_bytes(3, 'big')), 0
        def var(n):
            o = [n & 127]
            while n > 127: n >>= 7; o.insert(0, n & 127 | 128)
            return bytes(o)
        for f, b in sorted(ev, key=lambda e: e[0]): trk += var(f - last) + b; last = f
        trk += b'\x81\x00\xff\x2f\x00'
        open(sys.argv[2], 'wb').write(b'MThd\0\0\0\6\0\0\0\1' + (Q * 4).to_bytes(2, 'big') + b'MTrk' + len(trk).to_bytes(4, 'big') + trk)
        print('length %.0f s' % (t / HZ))
