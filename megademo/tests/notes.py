#!/usr/bin/env python3
"""The song against the tune: art/song1.c played by its own rules; every bass and lead note must be the tune's (music/part1.txt).
notes.py [midi.txt from the emulator: the same bytes must have been sent]"""
import re, sys
b = [int(x) for x in re.search(r'\{(.*)\}', open('art/song1.c').read(), re.S).group(1).replace('\n', '').split(',') if x]
i, t, ev, raw = 1, b[0], [], []
while b[i] != 255:
    n = b[i]; m = b[i + 1:i + 1 + n]; raw += m; k = 0
    while k < n: q = 2 if m[k] >> 4 in (12, 13) else 3; ev.append((t, m[k:k + q])); k += q
    t += b[i + 1 + n]; i += n + 2
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
num = lambda s: N[s[0]] + ('#' in s) + 12 * (int(re.search(r'\d', s).group()) + 1)
pat, order = {}, []; o = 0
for l in open('music/part1.txt'):
    if l[0] == '#': continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); pat[k] = v
bass, lead = [], []
for n, (a, _, c) in enumerate(order):
    for s in range(16):
        x = pat[a][s]; y = pat[c][s]
        if x != '.' and x[:2] != 'SL' and not (n == len(order) - 1 and s > 7): bass.append(((n * 16 + s) * 16, num(x) - 12))
        if y not in '.-' and num(y) >= 60: lead.append(((n * 16 + s) * 16, num(y) + 12))
on = lambda *cs: [(a, m[1]) for a, m in ev if m[0] >> 4 == 9 and m[2] and m[0] & 15 in cs]
gb = on(0); gl = [(a // 16 * 16, p) for a, p in on(3, 5) if a % 16 == 0]; grace = {a for a, p in on(5) if a % 16}
gl = [(a, p - 2 if any(a < g < a + 16 for g in grace) else p) for a, p in gl]
left = set()
for _, m in sorted(ev, key=lambda e: e[0]):
    if m[0] >> 4 == 9 and m[0] & 15 != 9: (left.add if m[2] else left.discard)((m[0] & 15, m[1]))
bad = gb != bass or gl != lead or bool(left) or t != 25600
print('notes: bass %d of %d %s, lead %d of %d %s, left sounding at the turn %d, length %.2f s' % (len(gb), len(bass), 'ok' if gb == bass else 'DIFFERS', len(gl), len(lead), 'ok' if gl == lead else 'DIFFERS', len(left), t / 100))
if len(sys.argv) > 1:
    s = [int(x, 16) for x in open(sys.argv[1]).read().split()]; n = 0
    while n < min(len(s), len(raw)) and s[n] == raw[n]: n += 1
    print('sent: %d bytes as in the song, then %d' % (n, len(s) - n)); bad |= n < 1000
    st = set(); k = 0
    while k < len(s):
        q = 2 if s[k] >> 4 in (12, 13) else 3; m = s[k:k + q]; k += q; assert m[0] & 128
        if m[0] >> 4 == 9 and m[0] & 15 != 9: (st.add if m[2] else st.discard)((m[0] & 15, m[1]))
        if m[0] >> 4 == 11 and m[1] in (120, 123): st = {x for x in st if x[0] != m[0] & 15}
    print('after Esc: %d notes left sounding' % len(st)); bad |= bool(st)
sys.exit(bad)
