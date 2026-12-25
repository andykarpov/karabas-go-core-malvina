#!/usr/bin/env python3
"""A song against its tune: art/song<n>.c played by its own rules; every bass and lead note must be the tune's (music/part<n>.txt).
notes.py n [midi.txt from the emulator: the same bytes must have been sent, from the song's beginning]"""
import re, sys
SONG = sys.argv.pop(1); T = {'1': 16, '2': 10, '3': 12, '4': 12, '5': 10, '6': 14, '7': 14, '8': 12}[SONG]
b = [int(x) for x in re.search(r'\{(.*)\}', open('art/song%s.c' % SONG).read(), re.S).group(1).replace('\n', '').split(',') if x]
i, t, ev, raw = 1, b[0], [], []
while b[i] != 255:
    n = b[i]; m = b[i + 1:i + 1 + n]; raw += m; k = 0
    while k < n: q = 2 if m[k] >> 4 in (12, 13) else 3; ev.append((t, m[k:k + q])); k += q
    t += b[i + 1 + n]; i += n + 2
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
num = lambda s: N[s[0]] + ('#' in s) + 12 * (int(re.search(r'\d', s).group()) + 1)
pat, order = {}, []; o = 0
for l in open('music/part%s.txt' % SONG):
    if l[0] == '#': continue
    if l.strip() == 'order': o = 1
    elif o: order += [x.split('/') for x in l.split()]
    else: k, *v = l.split(); pat[k] = v
bass, lead = [], []
for n2, (_, g, c) in enumerate(order if SONG == '2' else []):
    for s in range(16):
        x = pat[g][s]; y = pat[c][s]
        if x != '-': bass.append(((n2 * 16 + s) * T, num(x)))
        if 5 <= int(c[1:]) < 20 and y != '-': lead.append(((n2 * 16 + s) * T, num(y)))
for n1, (a, _, c) in enumerate(order if SONG == '1' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[c][s]
        if x != '.' and x[:2] != 'SL' and not (n1 == len(order) - 1 and s > 7): bass.append(((n1 * 16 + s) * T, num(x) - 12))
        if y not in '.-' and num(y) >= 60: lead.append(((n1 * 16 + s) * T, num(y) + 12))
for i, (a, g, _) in enumerate(order if SONG == '3' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        if int(a[1:]) < 10 or x[-1] == 's': bass.append(((i * 16 + s) * T, num(x)))
        if y[-1] not in '*!tT.-': lead.append(((i * 16 + s) * T, num(y)))
for i, (a, g, _) in enumerate(order if SONG == '4' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        if x != '.': bass.append(((i * 16 + s) * T, num(x)))
        if y[-1] not in '!t.-': lead.append(((i * 16 + s) * T, num(y) + 12))
for i, (a, g, _) in enumerate(order if SONG == '5' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        bass.append(((i * 16 + s) * T, num(x)))
        if y[-1] not in '!t*.-': lead.append(((i * 16 + s) * T, num(y)))
for i, (a, g, _) in enumerate(order if SONG == '6' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        if x[0] != '.': bass.append(((i * 16 + s) * T, num(x)))
        if y[-1] not in '!&.-': lead.append(((i * 16 + s) * T, num(y) + 12))
for i, (a, g, _) in enumerate(order if SONG == '7' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        if x[0] not in '.-': bass.append(((i * 16 + s) * T, num(x)))
        elif a == 'A8' and s == 0: bass.append((i * 16 * T, {'C9': 34, 'C10': 37, 'C11': 39, 'C12': 34}[_]))
        if y[-1] not in '!&~.-': lead.append(((i * 16 + s) * T, num(y) + (12 if num(y) < 60 else 0)))
for i, (a, g, _) in enumerate(order if SONG == '8' else []):
    for s in range(16):
        x = pat[a][s]; y = pat[g][s]
        if x[0] not in '.-': bass.append(((i * 16 + s) * T, num(x)))
        if y[-1] not in '!.-': lead.append(((i * 16 + s) * T, num(y)))
on = lambda *cs: [(a, m[1]) for a, m in ev if m[0] >> 4 == 9 and m[2] and m[0] & 15 in cs]
gb = on(0); gl = [(a // 16 * 16, p) for a, p in on(3, 5) if a % 16 == 0]; grace = {a for a, p in on(5) if a % 16}
gl = [(a, p - 2 if any(a < g < a + 16 for g in grace) else p) for a, p in gl]
left = set()
for _, m in sorted(ev, key=lambda e: e[0]):
    if m[0] >> 4 == 9 and m[0] & 15 != 9: (left.add if m[2] else left.discard)((m[0] & 15, m[1]))
if SONG != '1': gl = on(3)
bad = gb != bass or gl != lead or bool(left) or t != len(order) * 16 * T
print('notes: bass %d of %d %s, lead %d of %d %s, left sounding at the turn %d, length %.2f s' % (len(gb), len(bass), 'ok' if gb == bass else 'DIFFERS', len(gl), len(lead), 'ok' if gl == lead else 'DIFFERS', len(left), t / 100))
if len(sys.argv) > 1:
    s = [int(x, 16) for x in open(sys.argv[1]).read().split()]; n = 0; h = raw[:60]
    s = s[next(i for i in range(len(s)) if s[i:i + 60] == h):]
    while n < min(len(s), len(raw)) and s[n] == raw[n]: n += 1
    print('sent: %d bytes as in the song, then %d' % (n, len(s) - n)); bad |= n < 1000
    st = set(); k = 0
    while k < len(s):
        q = 2 if s[k] >> 4 in (12, 13) else 3; m = s[k:k + q]; k += q; assert m[0] & 128
        if m[0] >> 4 == 9 and m[0] & 15 != 9: (st.add if m[2] else st.discard)((m[0] & 15, m[1]))
        if m[0] >> 4 == 11 and m[1] in (120, 123): st = {x for x in st if x[0] != m[0] & 15}
    print('after the end: %d notes left sounding' % len(st)); bad |= bool(st)
sys.exit(bad)
