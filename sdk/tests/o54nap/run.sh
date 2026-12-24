#!/bin/bash
# О54 o54nap: NAPLPS (apps/bbs/nap.c): naphost.c on this PC, on the 68000 in the emulator: the same lines; then against broken sources
# of nap.c, on the PC. O54_UPDATE=1: pages.txt written, after a look at the pictures in <build dir>/pages.   run.sh <build dir> <emulator>
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/../../apps/bbs" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir -p "$O/pages"
gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -Werror -I"$APP" -o "$O/naphost" "$HERE/naphost.c" "$APP/nap.c"
if [ -n "$O54_UPDATE" ]; then "$O/naphost" "" "$O/pages" | sed -n 's/^page \([^ ]* [0-9a-f]*\)$/\1/p' > "$HERE/pages.txt"; echo "o54nap: pages.txt written, the pictures: $O/pages"; fi
"$O/naphost" "$HERE/pages.txt" "$O/pages" > "$T/pc.txt" 2>&1 || { grep -v '^noise [0-9]* ' "$T/pc.txt" | grep "WRONG\|rror" ; echo "o54nap: FAILED (the pictures: $O/pages)"; exit 1; }
"$EMU" --load "$O/m68k/build/naphost.mvx" --frames 20000 --quiet > "$T/m68k.txt" 2>&1 || true
sed -n '/^page \|^noise \|^naphost: \|WRONG/p' "$T/m68k.txt" > "$T/a.txt"
cmp "$T/pc.txt" "$T/a.txt" || { diff "$T/pc.txt" "$T/a.txt" | head -20; tail -5 "$T/m68k.txt"; echo "o54nap: FAILED (not the same on the 68000)"; exit 1; }
echo "o54nap: $(tail -1 "$T/pc.txt"), $(grep -c '^page' "$T/pc.txt") pages, the same on the 68000"
n=0
mutant() {   # $1 = what, $2 = sed script
	mut_gate "$APP/nap.c" || return 0
	sed "$2" "$APP/nap.c" > "$T/nap.c"
	cmp -s "$APP/nap.c" "$T/nap.c" && { echo "o54nap: mutation '$1' changed nothing"; exit 1; }
	gcc -std=gnu99 -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$APP" -o "$T/host" "$HERE/naphost.c" "$T/nap.c" || { echo "o54nap: mutation '$1' does not build"; exit 1; }
	if timeout 60 "$T/host" "$HERE/pages.txt" > "$T/out.txt" 2>&1; then echo "o54nap: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a control after NSR eaten"              's/if (n->pend \&\& (c \& 0x60)) {/if (n->pend) {/'
mutant "a macro of itself without an end"       's/ || n->deep == NAP_DEEP) return;/) return;/'
mutant "a macro for the service played"         's/ || m->w == 3 || / || /'
mutant "the memory for macros without an end"   's/^\tif (n->npool < NAP_POOL) //'
mutant "a macro gone: the others not moved"     's/^\t\tif (n->macro\[i\].n \&\& n->macro\[i\].at > at) .*$//'
mutant "no pauses"                              's/{ n->waiting = 1; n->until/{ n->waiting = 0; n->until/'
mutant "blinking twice as slow"                 's/b->next += (b->lit ? b->on : b->off) \* 100u;/b->next += (b->lit ? b->on : b->off) * 200u;/'
mutant "17 of them blink"                       's/ || n->nbl == NAP_BLINKS) return;/) return;/'
mutant "ESC % @ unnoticed"                      "s/{ word_out(n); n->leave = 1; return; }/return;/"
mutant "a character 15 dots wide"               's/((x + 32) >> 4) \* n->kx/(x >> 4) * n->kx/'
mutant "proportional: a whole field must fit"   's/^\t\tn->lw = wide ? wide : ab(n->cw);$/\t\tn->lw = ab(n->cw);/'
mutant "words cut in two"                       's/^\tif (!in) { to_start(n); feed_line(n, 0); }$//'
mutant "no scrolling"                           's/if (n->scroll) { n->ty += o;/if (0) { n->ty += o;/'
mutant "the mirror forgotten"                   's/^\tif (n->cw < 0) { int t = w - u1;.*$//'
mutant "turned the other way"                   's/case 1: X0 = -v1; X1 = -v0;/case 1: X0 = v0; X1 = v1;/'
mutant "a mask not made anew"                   's/n->tpat != pat || n->tilew/!n->tpat || n->tilew/; s/^\t\tn->tpat = 0;$//'
mutant "a letter's dots outside of the box"     's/^\tdrew(n, x0, y0, x1, y1);$/\tdrew(n, x0, y0, x0, y0);/'
mutant "a row beside the picture"               's/^\tif (b >= n->tw) b = n->tw - 1;$//'
mutant "three bits a colour"                    's/i < k \&\& bits < 5; i++/i < k \&\& bits < 3; i++/; s/s >= 0 \&\& bits < 5; s -= 3/s >= 0 \&\& bits < 3; s -= 3/'
mutant "a colour set: all are new"              's/^\tn->newpal |= (uint16_t)(1u << i);$/\tn->newpal = 0xFFFF;/'
mutant "a Japanese set drawn"                   "s/^\tif (i == '\$' || n->inter2 == '\$') .*$//"
mutant "a repeat past the line's end"           's/ || !fits(n, \&r)) n->rep = 0;/) ;/'
mutant "a command without an end"               's/return n->work - n->work0 > MOST;/return 0;/'
[ $n = 0 ] || echo "o54nap: $n mutations caught"
