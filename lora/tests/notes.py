#!/usr/bin/env python3
"""A song against its tune: art/song<n>.c played by its own rules. Every note of the tune's own line, bass and buzz (music/part<n>.txt, one pitch class) must sound at its
time, in some octave; no key is left down.   notes.py n [midi.txt from the emulator: the same bytes must have been sent from the song's beginning]"""
import re, sys
P = int(sys.argv[1]); T = {1: 12, 2: 12, 3: 16, 4: 12, 5: 12, 6: 12, 7: 13.42, 8: 12, 9: 16}[P]; W = 12 if P == 9 else 16; ROUNDS = 2 if P in (1, 6) else 1
b = [int(x) for x in re.search(r'\{(.*)\}', open('art/song%d.c' % P).read(), re.S).group(1).replace('\n', '').split(',') if x]
i, t, ev, raw = 1, b[0], [], []
while b[i] != 255:
    n = b[i]; m = b[i + 1:i + 1 + n]; raw += m; k = 0
    while k < n: q = 2 if m[k] >> 4 in (12, 13) else 3; ev.append((t, m[k:k + q])); k += q
    t += b[i + 1 + n]; i += n + 2
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}; num = lambda s: (N[s[0]] + ('#' in s)) % 12
pat, order, o = {}, [], 0
for l in open('music/part%d.txt' % P):
    if l[0] == '#' or not l.strip(): continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); pat[k] = v
at = {}
for a, m in ev:
    if m[0] >> 4 == 9 and m[2] and m[0] & 15 in (0, 3, 5): at.setdefault(a, set()).add(m[1] % 12)
want = miss = 0
for r in range(ROUNDS):
    for n, c in enumerate(order):
        for v in c:
            for s, tok in enumerate(pat[v]):
                if tok[0] in '.-t' or not tok.strip('ksh'): continue
                pc = {num(x) for x in tok.lstrip('ksh').split('/')}
                if len(pc) > 1: continue
                want += 1; miss += not pc <= at.get(round(((r * len(order) + n) * W + s) * T), set())
left = set()
for _, m in ev:
    if m[0] >> 4 == 9 and m[0] & 15 != 9: (left.add if m[2] else left.discard)((m[0] & 15, m[1]))
END = round(ROUNDS * len(order) * W * T); bad = miss or left or t != END
print('song%d: %d notes of the tune, missing %d; keys left down %d; %.2f s %s' % (P, want, miss, len(left), t / 100, 'ok' if t == END else 'WRONG LENGTH'))
if len(sys.argv) > 2:
    s = [int(x, 16) for x in open(sys.argv[2]).read().split()]; n = 0; h = raw[:60]
    s = s[next(i for i in range(len(s)) if s[i:i + 60] == h):]
    while n < min(len(s), len(raw)) and s[n] == raw[n]: n += 1
    st = set(); k = 0
    while k < len(s):
        q = 2 if s[k] >> 4 in (12, 13) else 3; m = s[k:k + q]; k += q; assert m[0] & 128
        if m[0] >> 4 == 9 and m[0] & 15 != 9: (st.add if m[2] else st.discard)((m[0] & 15, m[1]))
        if m[0] >> 4 == 11 and m[1] in (120, 123): st = {x for x in st if x[0] != m[0] & 15}
    print('sent: %d bytes as in the song, then %d; after the end %d keys down' % (n, len(s) - n, len(st))); bad = bad or n < 1000 or st
sys.exit(bool(bad))
