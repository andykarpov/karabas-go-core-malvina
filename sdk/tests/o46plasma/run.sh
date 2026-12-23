#!/bin/bash
# О46 o46plasma: «Плазма» — platocore.c on the PC (platohost.c), then Plasma.mvx in the emulator (plamain.c) against
# platosrv.py on this PC (made-up pages). Frames against ref/ (o46check.py; O46_UPDATE=1 make o46plasma: written, after a
# look). Then the same against broken sources of platocore.c (on the PC) and plasma.c (in the emulator).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Plasma.mvx> "<plasma rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; FONTS=$6
UPDATE=${O46_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

host() {   # $1 = platocore.c: platohost passes
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$SDK/apps/plasma" -o "$T/platohost" "$HERE/platohost.c" "$1" 2> "$T/cc.log" \
		&& timeout 30 "$T/platohost" > "$T/host.txt" 2>&1   # a mutant may loop
}
host "$SDK/apps/plasma/platocore.c" || { cat "$T/cc.log" "$T/host.txt"; echo "o46plasma: FAILED (platohost)"; exit 1; }
echo "o46plasma: core: $(grep -c ' ok$' "$T/host.txt") checks ok"

cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true

passes() {   # $1 = Plasma.mvx
	local o=$O4/o46p_out.txt
	[ -n "$SRV" ] && kill "$SRV" 2>/dev/null && wait "$SRV" 2>/dev/null || true
	rm -f -- "$T"/*_000.png "$T/ports" "$O4/o46p_check.txt"
	python3 -u "$HERE/platosrv.py" "$O4/o46p_srv.log" > "$T/ports" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
	cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Plasma.mvx
	(cd "$T" && timeout "${O46_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 60000 --quiet --debug-fifo 8 \
		--esp-net simnet > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O46PLASMA END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/o46check.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o46p_check.txt" 2>&1
}
s=$SECONDS
passes "$APP" || { grep -v ' ok$' "$O4/o46p_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o46p_check.txt" 2>/dev/null || true
	rm -rf -- "${O4:?}/o46p_fail"; mkdir -p "$O4/o46p_fail"; cp "$T"/*.png "$O4/o46p_fail/" 2>/dev/null || true; echo "o46plasma: FAILED (frames: $O4/o46p_fail)"; exit 1; }
echo "o46plasma: $(grep -c ' ok$' "$O4/o46p_out.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^o46check: //' "$O4/o46p_check.txt")"
for f in "$T"/*_000.png; do [ -f "$f" ] && cp "$f" "$O4/o46_$(basename "$f" _000.png).png"; done
echo "o46plasma: frames to look at: $O4/o46_p1.png .. p9.png"

[ -n "$O46_NO_MUTANTS" ] && exit 0
n=0
cmutant() {   # $1 = what, $2 = sed script on apps/plasma/platocore.c: platohost must fail
	mut_gate "$SDK/apps/plasma/platocore.c" || return 0
	sed "$2" "$SDK/apps/plasma/platocore.c" > "$T/platocore.c"
	cmp -s "$SDK/apps/plasma/platocore.c" "$T/platocore.c" && { echo "o46plasma: mutation '$1' changed nothing"; exit 1; }
	if host "$T/platocore.c"; then echo "o46plasma: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on apps/plasma/plasma.c
	mut_gate "$SDK/apps/plasma/plasma.c" || return 0
	sed "$2" "$SDK/apps/plasma/plasma.c" > "$T/plasma.c"
	cmp -s "$SDK/apps/plasma/plasma.c" "$T/plasma.c" && { echo "o46plasma: mutation '$1' changed nothing"; exit 1; }
	sed -i "s|\"../online/online.h\"|\"$SDK/apps/online/online.h\"|" "$T/plasma.c"
	$REBUILD PLA_SRC="$T/plasma.c" PLA_OUT="$T/m" > /dev/null 2>&1 || { echo "o46plasma: mutation '$1' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 O46_TIMEOUT=200 passes "$T/m.mvx"; then echo "o46plasma: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmutant "ESC STX in the PLATO mode clears"       's/^\tcase 0x03: to_tty(p); break;/\tcase 0x02: to_plato(p); break;\n&/'
cmutant "a block leaves the place"               's/^\t\tp->y = wrap(p->y - 15);.*$//'
cmutant "lines joined over GS"                   's/^\tp->sub = 0;$//'
cmutant "a coordinate's low x forgotten"         's/case 2: p->lowx = c \& 31; act(p);/case 2: act(p); p->lowx = c \& 31;/'
cmutant "double size: 8 a character"             's/if (p->bold) { dx \*= 2; dy \*= 2; }/(void)0;/'
cmutant "a loaded character upside down"         's/rows\[15 - r\]/rows[r]/'
cmutant "touches sent unasked"                   's/p->tty || !p->touch || x < 0/p->tty || x < 0/'
cmutant "the second keys without ESC"            's/if (c \& 0x80) b\[n++\] = 0x1b;/(void)0;/'
cmutant "a doubled FF: two"                      's/if (raw == 0xff \&\& p->last == 0xff)/if (0)/'
cmutant "colours: red and blue swapped"          's/p->rgb |= (uint32_t)(c \& 0x3f) << (6 \* p->phase);/p->rgb |= (uint32_t)(c \& 0x3f) << (18 - 6 * p->phase);/'
cmutant "CR to the left edge, not the margin"    's/else p->x = p->margin;/else p->x = 0;/'
mutant "the orange look: the old picture stays"  's/^\tlook_again();$//'
mutant "drawn again without the loaded characters" 's/^\tmemcpy(loaded, snap.loaded, sizeof loaded);$/\tmemset(loaded, 0, sizeof loaded);/; s/memcpy(hist + nhist, b + i, k); nhist += k;/memcpy(hist + nhist, b + i, k); nhist += k > 200 ? 200 : k;/'
mutant "drawn again: the answers sent again"     's/if (!replay) onl_send(b, n);/onl_send(b, n); if (replay) onl_send("b", 1);/'
mutant "paint: only the run of the place"        's/for (int d = -1; d <= 1; d += 2) {/for (int d = 3; d <= 1; d += 2) {/'
mutant "the erase mode writes"                   's/shade(rgb\[P.mode == PL_ERASE || P.mode == PL_INVERSE\])/shade(rgb[P.mode == PL_INVERSE])/'
mutant "a touch upside down"                     's/SCR - 1 - (ev.y - py0)/ev.y - py0/'
mutant "with SHIFT: nothing"                     's/(mv_ui_get(u, c_shift) ? PK_SHIFT : 0)/0/'
mutant "lost: not said"                          's/if (term) lost(); else onl_fail();/if (!term) onl_fail();/'
mutant "the panel's state not in the settings"   's/"keys %d\\norange %d\\n", keys_on, orange/"keys %d\\norange %d\\n", keys_on, 0/'
echo "o46plasma: $n mutations caught"
