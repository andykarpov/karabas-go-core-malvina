#!/usr/bin/env python3
"""A song of The Lora: the tune by steps (music/part<n>.txt: every note of the original's three voices) and an arrangement around it for the
SAM2695 -> MIDI bytes by ticks of 10 ms.   mksong.py <n> music/part<n>.txt art/song<n>.c [out.mid]
A token: - held, . silent; else a drum (k kick, s snare, h click, t tom) with its note[/note...], e: the envelope sounded (a buzz)."""
import re, sys, collections
P = int(sys.argv[1]); N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
def num(s): return N[s[0]] + ('#' in s) + 12 * (int(s[-1]) + 1)
KICK, SNARE, CLAP, HAT, PEDAL, OPEN, CRASH, RIDE, TAMB, SHAKER = 36, 40, 39, 42, 44, 46, 49, 51, 54, 70
#             channel, program, volume, pan, reverb, chorus
SOUND = {'bass': (0, 38, 112, 64, 6, 0), 'sub': (1, 39, 72, 64, 10, 0), 'gate': (2, 90, 66, 40, 60, 50), 'lead': (3, 81, 78, 60, 88, 52), 'high': (4, 80, 50, 76, 98, 60),
         'riff': (5, 81, 80, 50, 56, 44), 'five': (6, 90, 62, 82, 60, 50), 'pad': (7, 89, 80, 64, 98, 60), 'glass': (8, 98, 68, 92, 108, 50), 'str': (11, 50, 58, 72, 98, 50), 'rev': (10, 119, 88, 64, 60, 0)}
# T: ticks a step; W: steps a bar; beat: steps; up / rup: how many octaves the lead / the buzz go up; arp: which notes of the chord run; rounds: the tune is
# played so many times, each its own way; four: a straight kick under the full bars; swing: the hats
C = {1: dict(T=12, arp=(0, 1, 2, 3, 1, 2, 3, 2, 0, 1, 2, 3, 4, 3, 2, 1), rounds=2, four=1, low=60, sound=dict(lead=(3, 81, 76, 60, 92, 56), glass=(8, 98, 74, 90, 114, 50))),
     2: dict(T=12, arp=(0, 2, 1, 2, 3, 2, 1, 2) * 2, rounds=1, four=0, low=58, sound=dict(gate=(2, 62, 58, 42, 56, 30), riff=(5, 87, 62, 50, 50, 30), lead=(3, 80, 80, 60, 80, 50))),
     3: dict(T=16, calm=((24, 28), (56, 60)), arp=(0, 2, 4, 3, 1, 3, 2, 4) * 2, rounds=1, four=0, low=60, half=1, sound=dict(bass=(0, 39, 108, 64, 10, 0), lead=(3, 82, 72, 60, 100, 56), gate=(2, 88, 72, 44, 90, 50), glass=(8, 11, 70, 88, 112, 40))),
     4: dict(T=12, arp=(0, 1, 2, 1, 3, 1, 2, 1) * 2, rounds=1, four=1, low=69, sound=dict(riff=(5, 81, 74, 48, 46, 40), gate=(2, 90, 62, 42, 60, 50))),
     5: dict(T=12, calm=((0, 4), (56, 64), (76, 80)), arp=(0, 2, 1, 3, 2, 4, 3, 1) * 2, rounds=1, four=1, low=69, sound=dict(riff=(5, 87, 66, 46, 50, 30), high=(4, 80, 44, 78, 100, 60))),
     6: dict(T=12, arp=(0, 3, 1, 3, 2, 3, 1, 4) * 2, rounds=2, four=1, low=99, sound=dict(lead=(3, 80, 82, 60, 90, 54), gate=(2, 81, 54, 40, 50, 40), glass=(8, 98, 66, 92, 112, 50))),
     7: dict(T=13.42, arp=(0,), rounds=1, four=0, low=0, sound=dict(bass=(0, 34, 124, 64, 8, 0), gate=(2, 30, 108, 26, 22, 0), lead=(3, 29, 120, 58, 54, 10), five=(4, 29, 92, 102, 22, 0), riff=(5, 29, 106, 84, 54, 10), pad=(7, 26, 112, 76, 70, 16), glass=(8, 27, 110, 52, 60, 24))),
     8: dict(T=12, calm=((24, 28), (72, 76), (96, 100), (120, 124)), arp=(0, 1, 2, 3, 2, 1, 3, 4) * 2, rounds=1, four=1, low=60, sound=dict(riff=(5, 81, 80, 50, 60, 44), glass=(8, 98, 64, 92, 112, 50))),
     9: dict(T=16, calm=((28, 32), (60, 64)), W=12, beat=3, arp=(0, 1, 2, 3, 2, 1, 0, 2, 4, 3, 2, 1), rounds=1, four=1, low=54, sound=dict(lead=(3, 82, 74, 60, 92, 54), riff=(5, 81, 74, 50, 60, 44), str=(11, 50, 52, 72, 100, 50)))}[P]
T = C['T']; W = C.get('W', 16); BEAT = C.get('beat', 4); INS = dict(SOUND, **C['sound'])
pat, order, o = {}, [], 0
for l in open(sys.argv[2]):
    if l[0] == '#' or not l.strip(): continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); assert len(v) == W, k; pat[k] = v
ONE = len(order); BARS = ONE * C['rounds']; END = round(BARS * W * T)
ev = []; on = collections.defaultdict(list); drums = {}
def note(ins, st, ln, p, v):
    if st * T < END: on[INS[ins][0], p].append([round(st * T), max(round((st + ln) * T) - 1, round(st * T) + 2), int(v)])
def drum(st, p, v):
    a = round(st * T)
    if a < END: drums[a, p] = max(int(v), drums.get((a, p), 0))
# ---------------------------------------------------------------- what the original plays: (step, length, notes, drum, buzz) of each voice
def voice(k):
    r = []; toks = [t for b in order for t in pat[b[k]]]
    for i, t in enumerate(toks):
        if t == '-':
            if r and r[-1][0] + r[-1][1] == i and r[-1][2]: r[-1][1] += 1
        elif t != '.':
            d = t[0] if t[0] in 'ksht' else ''; q = t[len(d):]; e = q.endswith('e'); q = q.rstrip('e'); r.append([i, 1, sorted(num(x) for x in q.split('/')) if q else [], d, e])
    return r
V = [voice(k) for k in range(len(order[0]))]
def role(n):                                             # of a voice's note
    ps = n[2]; pcs = {p % 12 for p in ps}
    if not ps: return ''
    if len(pcs) > 1 and not (len(pcs) == 2 and max(ps) - min(ps) > 19): return 'chord'
    if max(ps) <= 51: return 'bass'
    if n[4] and max(ps) < C['low']: return 'riff'
    return 'tune'
roles = [[(role(n), n) for n in v] for v in V]
# part 1: the tune is moved by octaves a whole phrase at a time (a rest of a bar ends one): one note alone moved falls out of the line and is heard as lost
MOVE = {}
for v in roles:
    ph = []
    for n in [n for r, n in v if r == 'tune'] + [None]:
        if ph and (n is None or n[0] - ph[-1][0] - ph[-1][1] >= W):
            ps = [x[2][-1] for x in ph]; k = min((-36, -24, -12, 0, 12, 24, 36), key=lambda k: (sum(max(0, 64 - p - k) + max(0, p + k - 91) for p in ps), abs(k)))
            for x in ph: MOVE[id(x)] = (k, max(ps) + k > 84)
            ph = []
        if n: ph.append(n)
kicked = [0] * ONE; snared = [0] * ONE; has = [set() for _ in order]
for v in roles:
    for r, (st, ln, ps, d, e) in v:
        b = st // W; kicked[b] += d == 'k'; snared[b] += d == 's'
        for q in range(b, min(ONE, (st + ln - 1) // W + 1)): has[q].add(r)
# ---------------------------------------------------------------- the chord of each half of a bar
HALF = W // 2; CH = []
SHAPE = {'': (0, 4, 7), 'm': (0, 3, 7), '5': (0, 7, 12), 's': (0, 5, 7)}; last = None; key = collections.Counter()
for v in roles:
    for r, (st, ln, ps, d, e) in v:
        for p in ps: key[p % 12] += ln
SCALE = {p for p, _ in key.most_common(7)}
for h in range(ONE * W // HALF):
    w = collections.Counter(); low = None
    for v in roles:
        for r, (st, ln, ps, d, e) in v:
            a = min(st + ln, (h + 1) * HALF) - max(st, h * HALF)
            if a <= 0 or not ps: continue
            for p in {x % 12 for x in ps}: w[p] += a * {'chord': 3, 'bass': 2.2, 'riff': 1.2, 'tune': .7}[r]
            if r == 'bass' and (low is None or st % HALF == 0 and st >= h * HALF): low = min(ps) % 12
    if not w: CH.append(last); continue
    best = None
    for root in range(12):
        for q, sh in SHAPE.items():
            pc = {(root + x) % 12 for x in sh}; s = sum(w[p] for p in pc) - .55 * sum(v for p, v in w.items() if p not in pc) + (6 if root == low else 0) + (1.2 if q in ('', 'm') else 0)
            s -= sum(2.5 for p in pc if p not in SCALE); s += 1 if last and last[0] == root else 0
            if best is None or s > best[0]: best = (s, root, q)
    last = (best[1], best[2]); CH.append(last)
first = next(c for c in CH if c); CH = [c or first for c in CH]; seat = {}
def spans(b):                                            # of a bar: (from, how long, the chord)
    h = b * W // HALF; return [(0, W, CH[h])] if CH[h] == CH[h + 1] else [(0, HALF, CH[h]), (HALF, HALF, CH[h + 1])]
def at_(b, i): return next(c for a, l, c in spans(b) if a <= i < a + l)
def chord(c):                                            # its notes near the middle, five of them for the runs
    root, q = c
    if (root, q) not in seat:
        pc = [(root + x) % 12 for x in SHAPE[q]]; seat[root, q] = sorted({55 + (p - 55) % 12 for p in pc})
    s = seat[root, q]; return (s + [p + 12 for p in s] + [p + 24 for p in s])[:6]
def bassroot(c): return 28 + (c[0] - 28) % 12
# ---------------------------------------------------------------- the arrangement
def alike(b): return b and has[b] == has[b - 1] and (kicked[b] > 0) == (kicked[b - 1] > 0)
FULL = [kicked[b] + snared[b] > 1 or bool(snared[b]) for b in range(ONE)]
for b in range(1, ONE - 1): FULL[b] = FULL[b] or (FULL[b - 1] and FULL[b + 1])
CALM = {b for a, z in C.get('calm', ()) for b in range(a, z)}
LEVEL = [0 if not FULL[b] else 1 if 'bass' not in has[b] or b in CALM else 2 for b in range(ONE)]
new = [b for b in range(ONE) if b % 4 == 0 and (b == 0 or FULL[b] != FULL[b - 1] or LEVEL[b] != LEVEL[b - 1] or has[b] ^ has[b - 1] & {'tune', 'chord', 'riff'} and b % 8 == 0)]
QUIET = C.get('half'); SW = BEAT == 3
for rd in range(C['rounds'] if P != 7 else 0):
    R = rd * ONE * W; second = rd > 0 or C['rounds'] == 1
    # the three voices, every note of them
    for v in roles:
        for r, n_ in v:
            st, ln, ps, d, e = n_; s = R + st; b = st // W; i = st % W; acc = i % BEAT == 0; full = FULL[b]
            if d == 'k': drum(s, KICK, 118 if acc else 104)
            if d == 's': drum(s, SNARE, 112 if i % (2 * BEAT) == BEAT or ln > 1 else 92); drum(s, CLAP, 84) if full and i % (2 * BEAT) == BEAT else None
            if d == 't': drum(s, 50 if ps[-1] >= 55 else 47 if ps[-1] >= 51 else 45 if ps[-1] >= 47 else 43, 104 if acc else 92)
            if d == 'h' and full and not QUIET: drum(s, HAT, 50 if acc else 34)
            if d == 't': continue
            if r == 'bass':
                p = ps[0] - (12 if ps[0] > 47 else 0); long_ = ln > 2; note('bass', s, min(ln, 6) * .88, p, 114 if acc else 98)
                if full and second: note('sub', s, min(ln, 2) * .7, p + 12, 84 if i % BEAT == BEAT // 2 else 62)
            elif r == 'chord':
                top = [p for p in ps if p >= 52] or ps; top = [p - 12 if p > 79 else p for p in top]; top = sorted(set(top))[:4]
                if ln < 4:
                    for p in top: note('gate', s, ln * .7, p, 92 if acc else 74)
                    if len(ps) == 2 and full: note('five', s, ln * .6, top[-1], 58 if acc else 46)
                else:
                    for p in top: note('str', s, ln * .96, p, 74); note('gate', s, min(ln, 3) * .8, p, 84)
            elif r == 'riff':
                p = ps[-1]; note('riff', s, ln * .82, p, 106 if acc else 90); note('five', s, ln * .7, p + 12, 72 if acc else 58)
            elif r == 'tune':
                p, tall = MOVE[id(n_)] if P == 1 else (0, 0); p += ps[-1]; lo, hi = (60, 92) if P == 1 else (64, 88)
                while p < lo: p += 12
                while p > hi: p -= 12
                v_ = 106 if acc else 96; note('lead', s, ln - .12 if ln > 1 else .85, p, v_); note('high', s, ln - .14 if ln > 1 else .7, (p - 12 if tall else p + 12) if P == 1 else p + 12 if p < 79 else p, v_ - (30 if not second else 24))
                if ln >= 4:
                    for k in (1, 2, 3): note('glass', s + 3 * k - (0 if SW else .5), .45, p + (12 if p < 80 else 0), 76 - k * 16) if 3 * k < ln else None
                if ln >= 2 and full and P in (2, 4, 9) : note('five', s, ln * .8, p - 12, 66)
    # what is ours: chords under it, runs, the drums' sheen, how a part goes over into the next one
    for b in range(ONE):
        s0 = R + b * W; full = FULL[b]; level = LEVEL[b] if b > 3 or rd else min(1, LEVEL[b]); roomy = 'tune' not in has[b]; soft = not full
        nxt = (b + 1) % ONE; turn = (nxt in new or b % 8 == 7 or LEVEL[nxt] > LEVEL[b])
        for a, ln, c in spans(b):
            c = chord(c)
            for p in c[:3]: note('pad', s0 + a, ln * .97, p, 74 if full else 84)
            if soft or second and b % 16 >= 8: note('str', s0 + a, ln * .97, c[2] + 12, 54)
        if 'bass' not in has[b]:
            for q in (0, 1): note('bass', s0 + q * HALF, HALF * .9, bassroot(at_(b, q * HALF)), 82 if soft else 96)
        lead8 = b // 8 % 2
        for i in range(W):                               # the run: more of it where nothing is sung
            c = chord(at_(b, i)); k = C['arp'][i % len(C['arp'])]
            if roomy or soft: note('glass', s0 + i, .8, c[k] + 12, (78 if i % BEAT == 0 else 56) - (12 if 'chord' in has[b] and full else 0))
            elif lead8 and i % 2 == 0 and not QUIET: note('glass', s0 + i, .8, c[k] + 12, 48)
            elif QUIET and i % 2 == 0: note('glass', s0 + i, 1.6, c[k] + 12, 52)
        if level > 1 and 'chord' not in has[b] and not QUIET: # the chords breathe between the beats
            for i in range(W):
                if i % BEAT:
                    for p in chord(at_(b, i))[:3]: note('gate', s0 + i, .5, p + (12 if p < 60 else 0), {1: 44, 2: 78, 3: 58}[i % BEAT])
        if full:
            for i in range(0, W, BEAT):
                if C['four'] and level > 1 and not (P == 6 and rd == 0): drum(s0 + i, KICK, 118)
            for i in range(W):
                m = i % BEAT
                if level < 2 and (m or SW and i % 6): continue
                if SW: drum(s0 + i, (HAT, PEDAL, OPEN)[m], (56, 26, 66)[m])
                elif QUIET:
                    if i % 2 == 0: drum(s0 + i, RIDE if second and b % 16 >= 8 else HAT, 48 if m == 0 else 34)
                elif m == 2: drum(s0 + i, OPEN if C['four'] or lead8 else HAT, 74)
                else: drum(s0 + i, HAT, 52 if m == 0 else 34)
                if not SW and not QUIET and second and b % 16 >= 8 and i % 2: drum(s0 + i, SHAKER, 40)
            if level > 1 and snared[b] == 0 and not (turn and nxt in new):
                for i in range(BEAT, W, 2 * BEAT): drum(s0 + i, SNARE, 104); drum(s0 + i, CLAP, 80)
        elif b % ONE > 1 or rd:
            for i in range(0, W, BEAT): drum(s0 + i, RIDE, 46)
            for i in range(BEAT // 2, W, BEAT): drum(s0 + i, PEDAL, 36)
        if turn and full and b % 8 == 7:
            for k, p in enumerate((50, 48, 45, 43)): drum(s0 + W - 2 + k / 2, p, 88 + k * 6)
        if turn and not full and FULL[nxt]:              # the drums run in
            for i in range(W // 2): drum(s0 + W // 2 + i, SNARE, 44 + i * (64 // (W // 2)))
        if turn and (nxt in new): note('rev', s0 + W - 6 if W > 12 else s0 + 7, 5, 60, 92)
        if b in new and (b or rd): drum(s0, CRASH, 104)
        elif b % 8 == 0 and full and b: drum(s0, CRASH, 84)
# ---------------------------------------------------------------- part 7: a rock band, only what it plays, dry; nothing under it
def band():
    for st, ln, ps, d, e in V[0]:
        i = st % W; b = st // W; fill = order[b][0] in ('A3', 'A9') and i >= 10
        if ps: note('bass', st, ln * .9 if ln > 1 else .8, ps[0], 112 if i % 4 == 0 else 98)
        if d == 'k': drum(st, KICK, 120 if i % 8 == 0 else 108)
        if d == 's':
            if fill and i > 11: drum(st, (50, 48, 45, 43)[i - 12], 104 + (i - 12) * 5)
            else: drum(st, SNARE, 118 if i % 8 == 4 else 100)
    for k, ins in ((1, 'lead'), (3, 'riff')):
        for st, ln, ps, d, e in V[k]:
            if ps: note(ins, st, ln - .1 if ln > 1 else .9, ps[0], (112 if st % 4 == 0 else 102) - (6 if ins == 'riff' else 0))
    for st, ln, ps, d, e in V[2]:                        # two guitars, left and right: the right one leaves the lowest string out
        for j, p in enumerate(ps):
            note('gate', st, ln - .12 if ln > 1 else .5, p, 108 if ln > 1 else 80)
            if j or len(ps) < 3: note('five', st, ln - .12 if ln > 1 else .5, p, 100 if ln > 1 else 70)
    for b in range(ONE):
        a, c = order[b][0], order[b][2]; s = b * W; fill = a in ('A3', 'A9'); stop = a == 'A1'; wide = len(c) == 3; end = 10 if fill else W
        for i in range(0, end, 4 if wide else 2):
            if stop and 4 < i < 8: continue               # the stop of the riff is silent
            drum(s + i, RIDE if wide else HAT, (84 if i % 4 == 0 else 62))
        if wide:
            for i in range(2, end, 4): drum(s + i, RIDE, 56)
        if b == 0 or order[b - 1][0] in ('A3', 'A9') or a == 'A1': drum(s, CRASH, 112)
        if wide and b % 2 == 0: drum(s, CRASH, 100)
        # before the music is let in these two are heard alone, afterwards they are silent (part7.c): a clean guitar runs over the chords, another one hums the tune
        for h, (r, q) in enumerate({'C1': ((41, 3), (39, 4)), 'C2': ((46, 4), (48, 3)), 'C4': ((41, 3),), 'C5': ((39, 4),), 'C6': ((46, 4),), 'C7': ((48, 3),), 'C14': ((41, 3),), 'C15': ((39, 4),), 'C17': ((48, 4),), 'C18': ((49, 4),)}[c]):
            run = (0, 7, 12, 12 + q) if c in ('C1', 'C2') else (0, 7, 12, 12 + q, 19, 12 + q, 12, 7)
            for i, k in enumerate(run): note('glass', s + h * 8 + 2 * i, 3.4 if i < len(run) - 1 else 1.9, r + k, 96 if i == 0 else 78 if i % 2 == 0 else 70)
    for st, ln, ps, d, e in V[1]:
        if ps and order[st // W][1] not in ('B21', 'B22', 'B23', 'B24', 'B31', 'B32', 'B33', 'B34'): note('pad', st, ln - .1, ps[0], 92 if st % 4 == 0 else 82)
if P == 7: band()
# ---------------------------------------------------------------- into bytes
for (ch, p), l in on.items():
    l.sort(); m = []
    for a, z, v in l:                                    # the same key again: the note before ends first; twice at once: the louder one
        if m and m[-1][0] == a: m[-1][1] = max(m[-1][1], z); m[-1][2] = max(m[-1][2], v); continue
        if m and m[-1][1] >= a: m[-1][1] = a - 1
        m.append([a, z, v])
    for a, z, v in m:
        if z <= a: z = a + 1
        assert 20 <= p <= 108, (ch, p); ev.append((a, 2, bytes((0x90 | ch, p, min(127, v))))); ev.append((min(z, END - 1), 0, bytes((0x90 | ch, p, 0))))
for (a, p), v in drums.items(): ev.append((a, 1, bytes((0x99, p, min(127, v)))))
setup = b''.join(bytes((0xC0 | c, pr, 0xB0 | c, 7, vo, 0xB0 | c, 10, pa, 0xB0 | c, 91, re_, 0xB0 | c, 93, ch, 0xB0 | c, 11, 127)) for c, pr, vo, pa, re_, ch in INS.values()) + bytes((0xB9, 7, 112, 0xB9, 91, 46))
ev = [(0, -1, setup)] + sorted(ev, key=lambda e: e[:2]); out = []; t = i = 0; rate = collections.Counter()
while i < len(ev):
    j = i; b = b''
    while j < len(ev) and ev[j][0] == ev[i][0]: b += ev[j][2]; j += 1
    d = ev[i][0] - t; t = ev[i][0]; rate[t // 12] += len(b)
    while d > 254: out += [254, 0]; d -= 254
    out.append(d)
    for k in range(0, len(b), 252): out += ([0] if k else []) + [len(b[k:k + 252])] + list(b[k:k + 252])
    i = j
d = END - t
while d > 254: out += [254, 0]; d -= 254
out += [d, 255]
with open(sys.argv[3], 'w') as f:
    f.write('/* made by tools/mksong.py: do not edit */\n#include "mega.h"\nconst uint8_t song%d[%d] = {\n' % (P, len(out))); f.writelines(','.join(map(str, out[k:k + 40])) + ',\n' for k in range(0, len(out), 40)); f.write('};\n')
if len(sys.argv) > 4:                                    # 100 ticks a second: 96 of them are 0.96 s, called a quarter
    def vl(n): return bytes(([n >> 14 & 127 | 128] if n > 16383 else []) + ([n >> 7 & 127 | 128] if n > 127 else []) + [n & 127])
    tr = b'\0\xff\x51\x03' + (960000).to_bytes(3, 'big'); t = k = 0; msgs = []
    while k < len(setup): n = 2 if setup[k] >> 4 in (12, 13) else 3; msgs.append((0, setup[k:k + n])); k += n
    for a, m in msgs + [(e[0], e[2]) for e in ev[1:]]: tr += vl(a - t) + m; t = a
    tr += b'\0\xff\x2f\0'; open(sys.argv[4], 'wb').write(b'MThd\0\0\0\6\0\0\0\1' + (96).to_bytes(2, 'big') + b'MTrk' + len(tr).to_bytes(4, 'big') + tr)
sound = 0; top = 0
for a, r, m in ev[1:]:
    if m[0] >> 4 == 9 and m[0] & 15 != 9: sound += 1 if m[2] else -1; top = max(top, sound)
name = 'C C# D D# E F F# G G# A A# B'.split()
print('song%d: %d bars, %d bytes, %.1f s, %d events, voices to %d, busiest 0.12 s %d bytes, left %d; full %s; chords %s' % (P, BARS, len(out), END / 100, len(ev), top, max(list(rate.values())[1:]), sound,
      ''.join('.#'[x] for x in FULL), ' '.join('/'.join(dict.fromkeys(name[c[0]] + c[1] for c in CH[k * W // HALF:(k + 1) * W // HALF])) for k in range(min(ONE, 40)))))
