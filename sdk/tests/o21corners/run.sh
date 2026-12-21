#!/bin/bash
# О21.6 o21corners: corners. 1) cncore.c and cnai.c on the PC (cnhost.c, ASan), then broken copies of them (each must
# fail); 2) the same engine on the 68000 in the emulator (cnspeed.c): the same moves as on the PC, its speed and stack.
# 3) Corners.mvx in the emulator (cnmain.c) with the net task against fakesrv.py and cnbot (the other player, on the
# PC): frames and games.cfg against ref/ (cncheck.py; O21CORNERS_UPDATE=1 O21CORNERS_NO_MUTANTS=1 make o21corners: the
# references written, after a look), then broken copies of corners.c. O21CORNERS_REF=<dir>: other references.
#   run.sh <build dir> [<emulator> <cnspeed.mvx> <O4> <kernel test .mvx> <Corners.mvx> <corners rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/corners/cncore.c
AI=$SDK/apps/corners/cnai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 cncore.c, $2 cnai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/corners" -o "$T/cnhost" "$HERE/cnhost.c" "$1" "$2" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/cnhost" "$3" > "$T/host.txt" 2>&1 || return 1
}
host "$CORE" "$AI" 4 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21corners: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/corners" -o "$T/pc" "$HERE/cnspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^CNMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^CNMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'CNSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21corners: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21corners: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21corners: /'
fi
UPDATE=${O21CORNERS_UPDATE:+--update}
REF=${O21CORNERS_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Corners.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/corners_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/cnbot" "http://127.0.0.1:$port/api/malvina/game/" ho+d+b+c+h "$(sed -n 's/^#define NETFEN "\([^"]*\)".*/\1/p' "$HERE/cnmain.c")" > "$O4/corners_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Corners.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/corners_esp.log" > "$O4/corners_out.txt" 2>&1) || true
	local o=$O4/corners_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21CORNERS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep -c '^BOT END' "$O4/corners_bot.txt")" = 6 ] && grep -q '^BOT END h \(.\) \1$' "$O4/corners_bot.txt" \
		&& python3 "$HERE/cncheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/corners_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/corners" -iquote "$GAMES" -o "$T/cnbot" "$HERE/cnbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/checkers.set" ::System/Games/checkers.set
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/corners_out.txt" | grep -v '^EMU \|^CNSHOT\|^CFG' | tail -40; cat "$O4/corners_bot.txt" "$O4/corners_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/corners_fail"; mkdir -p "$O4/corners_fail"; cp "$T"/*.png "$T/srv.log" "$O4/corners_fail/" 2>/dev/null || true; echo "o21corners: FAILED (frames: $O4/corners_fail)"; exit 1; }
	echo "o21corners: $(grep -c ' ok$' "$O4/corners_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/corners_out.txt" | sed 's/^/o21corners: /'
	for k in $(seq 16); do [ ! -f "$T/u${k}_000.png" ] || cp "$T/u${k}_000.png" "$O4/corners_u$k.png"; done
	echo "o21corners: frames to look at: $O4/corners_u1.png .. u16.png"
	sed 's/^cncheck/o21corners/' "$O4/corners_check.txt"
fi
[ -n "$O21CORNERS_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21corners: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21corners: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21corners: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "jumps over nothing"                   "$CORE" 's/if (!(g->b\[o\] \& 7) || /if (/'
mutant "only own pieces jumped over"          "$CORE" 's/if (!(g->b\[o\] \& 7) || /if (g->b[o] != g->b[q] || /'
mutant "one jump only"                        "$CORE" 's/		if (done == n) break;/		break;/'
mutant "the slant everywhere"                 "$CORE" 's/int nd = g->rules == CN_SLANT ? 8 : 4, n = 0, done;/int nd = 8, n = 0, done;/'
mutant "the corner of 12 as of 9"             "$CORE" 's/w = rules == CN_12 ? 4 : 3;/w = rules == CN_12 ? 3 : 3;/'
mutant "white first: over at once"            "$CORE" 's/if (black_fills(g)) return CN_PLAY; /(void)black_fills(g); /'
mutant "white first: always one move more"    "$CORE" 's/if (black_fills(g)) return CN_PLAY; \*win = 0; return CN_CORNER;/(void)black_fills(g); return CN_PLAY;/'
mutant "both filled: white won"               "$CORE" 's/if (b) return CN_BOTH; //'
mutant "a piece may stay at home"             "$CORE" 's/if (n >= CN_HOME \&\& g->home\[last\])/if (0)/'
mutant "home a move early"                    "$CORE" 's/if (n >= CN_HOME \&\& /if (n >= CN_HOME - 1 \&\& /'
mutant "80 moves: the other won"              "$CORE" 's/\*win = g->in\[1\] > g->in\[0\];/*win = g->in[1] < g->in[0];/'
mutant "80 moves: white's enough"             "$CORE" 's/if (last \&\& n >= CN_LAST)/if (n >= CN_LAST)/'
mutant "a blocked side: not over"             "$CORE" 's/if (!can_move(g)) {/if (0 \&\& !can_move(g)) {/'
mutant "the counts not taken back"            "$CORE" 's/g->home\[0\] = u->home\[0\]; g->home\[1\] = u->home\[1\];/(void)0;/'
mutant "the key without the side"             "$CORE" 's/ ^ turn\[[01]\];/;/'
mutant "the value of one side only"           "$AI" 's/return (g->side ? -v : v) + 8;/return v + 8;/'
mutant "the last cells one column off"        "$AI" 's/x0 = c ? 1 : 6 - /x0 = c ? 1 : 5 - /'
mutant "the stop not asked"                   "$AI" 's/if (halt \&\& \*halt) return 0;//'
mutant "the budget not kept"                  "$AI" 's/if (++nodes >= budget) over = 1;/if (++nodes >= budget * 2) over = 1;/'
mutant "the ends not seen"                    "$AI" 's/if (st) return win < 0/if (st \&\& 0) return win < 0/'
umutant() {   # $1 = what, $2 = sed script on corners.c: Corners.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/corners/corners.c"
	mut_gate "$src" || return 0
	[ -n "$O21CORNERS_MUT" ] && [[ "$1" != *"$O21CORNERS_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21corners: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CORNERS_SRC="$T/m.c" CORNERS_OUT="$T/u" > /dev/null 2>&1 || { echo "o21corners: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21corners: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	UPDATE=
	umutant "my move back in the log: still in flight" 's/if (sd == side) inflight = has_pend = 0;/(void)0;/'
	umutant "the search in the window's task"          's/ai_task = mv_task_spawn(&sp);/ai_task = 0;/'
	umutant "a search not given up for a take-back"    's/^\tai_quit();\n\tint n/\tint n/;s/int n = two_here() || G.side != me ? 1 : 2;/int n = 1;/'
	umutant "the computer's games not counted"         's/ai_v\[G.rules\]\[level\]\[r\]++; cfg_write/cfg_write/'
	umutant "a false end taken"                        's/if (r == 0) ended(E_FALSE, -1);/(void)0;/'
	umutant "a game of a false end counted"            's/ || how == E_FALSE;/;/;s/mismatch = r == 0 ||/mismatch =/'
	umutant "my draw offer lost"                       's/if (my_offer \&\& !st) strcat(t, " =");/(void)0;/'
	umutant "the rules of the net game not read"       's/int k0 = rules_of(rl, \&bl);/int k0 = (rules_of(rl, \&bl), CN_12);/'
	umutant "a turned board's clicks"                  's/return view() ? cn_cell(N - 1 - f, N - 1 - r) : cn_cell(f, r);/return cn_cell(f, r);/'
	umutant "the corners not marked"                   's/if (z) {   .*$/if (0) { (void)z;/'
	umutant "the dots of every piece"                  's/if (all\[i\].from == sel) { bd.go/if (1) { bd.go/'
	umutant "the number of a move from the start"      's/(long)(G.base \/ 2 + ln + 1)/(long)(ln + 1)/;s/long n = (long)(G.base + i);/long n = (long)i;/'
	umutant "a drag moves nothing"                     's/if (q == from || q < 0 || !can_move() || !step(q)) sel = -1;/(void)q; (void)from; sel = -1;/'
	umutant "a dragged piece leaves a trail"           's/^\t\t\tif (x < ox + SQ \&\& ox < x + SQ.*$/\t\t\t(void)oy;/'
	umutant "a refused move not told"                  's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"           's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "a wrong move played on"                   's/|| !cn_parse(\&G, t, \&m)) { broken = 1; continue; }/|| !cn_parse(\&G, t, \&m)) continue;/'
fi
echo "o21corners: $n mutants caught"
