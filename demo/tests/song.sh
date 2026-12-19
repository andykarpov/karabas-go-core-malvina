#!/bin/bash
# The music in the emulator, the demo at its full length: the port sends the song byte for byte; the parts begin when their
# music does; after Space (parts skipped) and Esc (in the middle of a chord) no note is left sounding.
set -e
cd "$(dirname "$0")/.."; DEMO=$PWD; SDK=$(cd ../sdk && pwd); W=$DEMO/build/wsong; EMU=$(cd ../src/emu/build && pwd)/malvina-emu
mkdir -p "$W/build/art"
for f in *.c *.h *.S Makefile art tests; do ln -sfn "$DEMO/$f" "$W/$f"; done
make -s -C "$W" SDK="$SDK" DEFS=-DSONG_LOG 2>&1 | grep -E 'warning|error' || true
python3 tools/mksong.py "$W/build/song.c" "$W/build/song.mid" "$W/build/want.bin" >/dev/null
cmp -s "$W/build/song.c" <(sed '' art/song.c) || { echo "song: art/song.c is not what tools/mksong.py makes (make art)"; exit 1; }
key() { printf '%d key down %s\n%d key up %s\n' $1 $2 $(($1 + 2)) $2; }
{ key 2600 44; key 6000 44; key 6900 44; key 7400 41; } > "$W/skip.script"
cd "$W"
"$EMU" --load build/malvdemo.mvx --frames 15000 --quiet --midi build/full.txt > build/full.log & A=$!
"$EMU" --load build/malvdemo.mvx --frames 8000 --quiet --script skip.script --midi build/skip.txt > build/skip.log; wait $A
python3 - <<'P'
import sys
def msgs(p):
    b = [int(x, 16) for x in open(p).read().split()]; i, o = 0, []
    while i < len(b):
        assert b[i] & 128, ('not a status byte', p, i)
        n = 2 if b[i] >> 4 in (12, 13) else 3
        m = tuple(b[i:i + n]); assert len(m) == n and all(x < 128 for x in m[1:]), (p, i, m); o.append(m); i += n
    return o
def hanging(ms):
    on = set()
    for m in ms:
        if m[0] >> 4 == 9 and m[0] & 15 != 9: (on.add if m[2] else on.discard)((m[0] & 15, m[1]))
        if m[0] >> 4 == 11 and m[1] in (120, 123): on = {x for x in on if x[0] != m[0] & 15}
    return on
bad = 0
full = msgs('build/full.txt'); raw = bytes(int(x, 16) for x in open('build/full.txt').read().split())
want = open('build/want.bin', 'rb').read()
# without the resets at both ends and the turns of the secret
RESET = 16 * 23; body = raw[RESET:-RESET]; turns = len(body) - len(want); k = 0
while k < len(want) and body[k] == want[k]: k += 1
ok = turns > 0 and body[k + turns:] == want[k:]
print('song: %d bytes, the song %s, the secret %d bytes at %d' % (len(raw), 'byte for byte' if ok else 'DIFFERS', turns, k)); bad |= not ok
for n in ('full', 'skip'):
    h = hanging(msgs('build/%s.txt' % n)); log = open('build/%s.log' % n).read()
    end = 'demo: lines lost 0' in log
    print('song: %s: notes left sounding %d, %s' % (n, len(h), 'ended, 0 lines lost' if end else 'NOT ENDED WELL')); bad |= bool(h) or not end
ev = [(l.split()[1], int(l.split()[-1])) for l in open('build/full.log') if l.startswith('song:')]
print('song: gaps before the parts, frames:', [b[1] - a[1] for a, b in zip(ev, ev[1:]) if b[0] == 'begin'], 'begins', [e[1] for e in ev if e[0] == 'begin'])
raise SystemExit(bad)
P
