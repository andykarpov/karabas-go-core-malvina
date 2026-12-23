#!/bin/bash
# О49 o49bbs: «BBS» — bbscore.c on the PC (bbhost.c), then BBS.mvx in the emulator (bbmain.c) against bbssrv.py on this PC (made-up
# screens). Frames against ref/ (bbscheck.py; O49_UPDATE=1 make o49bbs: written, after a look). Then the same against broken
# sources of bbscore.c (on the PC) and bbs.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <BBS.mvx> "<bbs rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${O49_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = bbscore.c: bbhost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/bbs" -o "$T/bbhost" "$HERE/bbhost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/bbhost" > "$T/host.txt" 2>&1   # a mutant may loop
}
host "$SDK/apps/bbs/bbscore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "o49bbs: FAILED (bbhost)"; exit 1; }
echo "o49bbs: core: $(grep -c ' ok$' "$T/host.txt") checks ok"

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true

passes() {   # $1 = BBS.mvx
	local o=$O4/o49b_out.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/o49b_check.txt"
	python3 -u "$HERE/bbssrv.py" "$O4/o49b_srv.log" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/BBS.mvx
	(cd "$T" && timeout "${O49_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 60000 --quiet --debug-fifo 8 \
		--esp-net simnet > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O49BBS END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/bbscheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o49b_check.txt" 2>&1
}
s=$SECONDS
passes "$APP" || { grep -v ' ok$' "$O4/o49b_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o49b_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/o49b_fail"; mkdir -p "$O4/o49b_fail"; cp "$T"/*.png "$O4/o49b_fail/" 2>/dev/null || true; echo "o49bbs: FAILED (frames: $O4/o49b_fail)"; exit 1; }
echo "o49bbs: $(grep -c ' ok$' "$O4/o49b_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^bbscheck: //' "$O4/o49b_check.txt")"
for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o49b_$(basename "$f" _000.png).png"; done
echo "o49bbs: frames to look at: $O4/o49b_b1.png .. b12.png"

[ -n "$O49_NO_MUTANTS" ] && exit 0
n=0
cmutant() {   # $1 = what, $2 = sed script on apps/bbs/bbscore.c: bbhost must fail
	mut_gate "$SDK/apps/bbs/bbscore.c" || return 0
	sed "$2" "$SDK/apps/bbs/bbscore.c" > "$T/bbscore.c"
	cmp -s "$SDK/apps/bbs/bbscore.c" "$T/bbscore.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	if host "$T/bbscore.c"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/bbs/bbs.c
	mut_gate "$SDK/apps/bbs/bbs.c" || return 0
	sed "$2" "$SDK/apps/bbs/bbs.c" > "$T/bbs.c"
	cmp -s "$SDK/apps/bbs/bbs.c" "$T/bbs.c" && { echo "o49bbs: mutation '$1' changed nothing"; exit 1; }
	sed -i "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|" "$T/bbs.c"
	$REBUILD BBS_SRC="$T/bbs.c" BBS_OUT="$T/m" > /dev/null 2>&1 || { echo "o49bbs: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O49_TIMEOUT=200 passes "$T/m.mvx"; then echo "o49bbs: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmutant "the 80th character waits"                 's/^\tif (b->wrap) { b->x = 0; lf(b); }$/\tif (b->wrap) { b->x = BB_W - 1; }/'
cmutant "bold is not bright"                       's/if (b->bold \&\& f < 8) f += 8;//'
cmutant "ESC[2J stays where it is"                 's/^\t\tif (k == 2) clear(b);$/\t\tif (k == 2) { int x = b->x, y = b->y; clear(b); b->x = x; b->y = y; }/'
cmutant "cleared: black"                           's/ | (uint32_t)(b->inv ? 0 : b->bg) << 22;/;/'
cmutant "ESC[! waits for its end"                  's/if (c == 27 || b->inter) {/if (c == 27) {/'
cmutant "a font's name moves the cursor"           's/^\tif (b->inter) return;$//'
cmutant "a string without its end: for ever"       's/ || ++b->len > STR_MAX) / || (++b->len, 0)) /'
cmutant "a region's lines into the history"        's/if (a == 0 \&\& z == BB_H - 1) {/if (1) {/'
cmutant "the code page: only what comes"           's/^\t\tif (BB_BYTE(c)) b->ring\[i\] = .*$//'
cmutant "255 typed once"                           's/^\t\treturn k == IAC ? 2 : 1;$/\t\treturn 1;/'
cmutant "an option answered each time"             's/^\t\tif (b->him\[k\] == (verb == WILL)) return;$//'
cmutant "the size not told"                        's/if (o == 31 \&\& verb == DO \&\& b->send)/if (0)/'
mutant "scrolled: the picture stays"               's/^\t\tmv_copy(s, px0, py0, s, &r);$//'
mutant "in the history: a key does not come back"  's/^\tif (back) look_back(-back);$//'
mutant "the characters not kept"                   's/^\t\tonl_s\[onl_sel\].cp = B.cp;$//'
mutant "no blinking: nothing instead"              's/if (!blinks) g |= 8;/if (!blinks) g |= 0;/'
mutant "lost: not said"                            's/if (term) lost(); else onl_fail();/if (!term) onl_fail();/'
mutant "Enter pasted as LF"                        's/^\t\tif (c == .*) say("\\r", 1);$/\t\tif (c == 10) say("\\n", 1);/'
echo "o49bbs: $n mutations caught"
