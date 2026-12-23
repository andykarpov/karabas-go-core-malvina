#!/bin/bash
# О21.8 o21nardy: nardy. 1) ndcore.c and ndai.c on the PC (ndhost.c, ASan), the rules against another
# writing of them (ndrules.py), then broken copies of them (each must fail); 2) the same engine on the 68000 in the emulator (ndspeed.c): the same moves as on the PC, its speed and stack.
# 3) Nardy.mvx in the emulator (ndmain.c) with the net task against fakesrv.py and ndbot (the other player, on the
# PC): frames and games.cfg against ref/ (ndcheck.py; O21NARDY_UPDATE=1 O21NARDY_NO_MUTANTS=1 make o21nardy: the
# references written, after a look), then broken copies of nardy.c. O21NARDY_REF=<dir>: other references.
#   run.sh <build dir> [<emulator> <ndspeed.mvx> <O4> <kernel test .mvx> <Nardy.mvx> <nardy rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/nardy/ndcore.c
AI=$SDK/apps/nardy/ndai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 ndcore.c, $2 ndai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/nardy" "-DAI=\"$2\"" -o "$T/ndhost" "$HERE/ndhost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/ndhost" --rules > "$T/pos.txt" 2>&1 || { cp "$T/pos.txt" "$T/host.txt"; return 1; }
	python3 -I "$HERE/ndrules.py" < "$T/pos.txt" > "$T/rules.txt" || { cp "$T/rules.txt" "$T/host.txt"; return 1; }
	timeout 60 "$T/ndhost" "$3" > "$T/host.txt" 2>&1 || return 1
	sed -i "1i$(sed 's/^ndrules/o21nardy/' "$T/rules.txt")" "$T/host.txt"
}
host "$CORE" "$AI" 8 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21nardy: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/nardy" -o "$T/pc" "$HERE/ndspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^NDMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^NDMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'NDSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21nardy: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21nardy: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21nardy: /'
fi
UPDATE=${O21NARDY_UPDATE:+--update}
REF=${O21NARDY_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Nardy.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/nardy_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/ndbot" "http://127.0.0.1:$port/api/malvina/game/" hh+b+n+r+c+h "w/6*2,1*1/3*2,1*1" > "$O4/nardy_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Nardy.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/nardy_esp.log" > "$O4/nardy_out.txt" 2>&1) || true
	local o=$O4/nardy_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21NARDY END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep -c '^BOT END' "$O4/nardy_bot.txt")" = 7 ] && grep -q '^BOT END h \(.\) \1$' "$O4/nardy_bot.txt" \
		&& python3 "$HERE/ndcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/nardy_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/nardy" -iquote "$GAMES" -o "$T/ndbot" "$HERE/ndbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/nardy.pak" ::System/Games/nardy.pak
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/nardy_out.txt" | grep -v '^EMU \|^NDSHOT\|^CFG' | tail -40; cat "$O4/nardy_bot.txt" "$O4/nardy_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/nardy_fail"; mkdir -p "$O4/nardy_fail"; cp "$T"/*.png "$T/srv.log" "$O4/nardy_fail/" 2>/dev/null || true; echo "o21nardy: FAILED (frames: $O4/nardy_fail)"; exit 1; }
	echo "o21nardy: $(grep -c ' ok$' "$O4/nardy_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/nardy_out.txt" | sed 's/^/o21nardy: /'
	for k in $(seq 15); do [ ! -f "$T/g${k}_000.png" ] || cp "$T/g${k}_000.png" "$O4/nardy_g$k.png"; done
	echo "o21nardy: frames to look at: $O4/nardy_g1.png .. g14.png"
	sed 's/^ndcheck/o21nardy/' "$O4/nardy_check.txt"
fi
[ -n "$O21NARDY_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21nardy: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21nardy: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21nardy: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "the head twice in a turn"                       "$CORE" 's/(from == 24 \&\& !head)/(from == 24 \&\& head < -9)/'
mutant "two off the head by 5-5 too"                    "$CORE" 's/(a == 3 || a == 4 || a == 6) ? 2/a > 2 ? 2/'
mutant "two off the head in any turn"                   "$CORE" 's/g->p.n\[c\]\[24\] == 15 \&\& a == b/a == b/'
mutant "onto the other's piece"                         "$CORE" 's/if (turned(his) >> (to - 1) \& 1) return 0;//'
mutant "six in a row never barred"                      "$CORE" 's/return !(r \& (first - 1));/(void)first; return 1;/'
mutant "six in a row always barred"                     "$CORE" 's/if (!r || p->n\[c ^ 1\]\[0\]) return 1;/if (!r) return 1;/;s/return !(r \& (first - 1));/(void)first; return 0;/'
mutant "six in a row by the mover's numbers"            "$CORE" 's/uint32_t r = turned(occ);/uint32_t r = occ;/'
mutant "the piece that leaves counted in the six"       "$CORE" 's/if (p->n\[c\]\[from\] == 1) occ \&= ~(1u << (from - 1));//'
mutant "off before all are home"                        "$CORE" 's/if (occ >> 6) return 0;/if (occ >> 7) return 0;/'
mutant "off by a bigger number from any point"          "$CORE" 's/return !to || !(occ >> from);/return 1;/'
mutant "one die played where two can be"                "$CORE" 's/g->need - 1) < g->need - 1) return -1;/g->need - 1) < 0) return -1;/'
mutant "the smaller of two where one goes"              "$CORE" 's/if (die != big \&\& any/if (0 \&\& any/'
mutant "a half turn read"                               "$CORE" 's/if (nd_ready(g) \&\& !strcmp(t, s)) return 1;/if (!strcmp(t, s)) return 1;/'
mutant "a turn read in another writing"                 "$CORE" 's/if (nd_ready(g) \&\& !strcmp(t, s)) return 1;/if (nd_ready(g)) return 1;/'
mutant "no mars"                                        "$CORE" 's/return g->p.n\[c ^ 1\]\[0\] ? 1 : 2; }/return 1; }/'
mutant "undo forgets the head"                          "$CORE" 's/^\tg->head = g->washead\[i\];$//'
mutant "ends of a turn taken for one another"           "$AI" 's/static const uint32_t ZN\[25\] = {.*$/static const uint32_t ZN[25] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25 }, ZZ[25] = {/;s/uint16_t \*tab = /(void)ZZ; uint16_t *tab = /'
mutant "the computer's one die: either"                 "$AI" 's/if (a != b \&\& L\[at\]->ns == 1) {/if (0) {/'
mutant "the two sides valued alike"                     "$AI" 's/- half(p, c ^ 1, w) + w->tempo/+ half(p, c ^ 1, w) + w->tempo/'
mutant "the replies not looked at"                      "$AI" 's/if (q->budget \&\& nt > 1/if (0 \&\& q->budget \&\& nt > 1/'
mutant "the budget not kept"                            "$AI" 's/k < nt \&\& r->looked < q->budget/k < nt/'
mutant "the stop not asked"                             "$AI" 's/return !(q->stop \&\& \*q->stop);/return 1;/'
mutant "the stop not asked in the replies"                   "$AI" 's/if (q->stop \&\& \*q->stop) { \*ok = 0; return 0; }/(void)ok;/'
umutant() {   # $1 = what, $2 = sed script on nardy.c: Nardy.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/nardy/nardy.c"
	mut_gate "$src" || return 0
	[ -n "$O21NARDY_MUT" ] && [[ "$1" != *"$O21NARDY_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21nardy: mutation '$1' changed nothing"; exit 1; }
	$REBUILD NARDY_SRC="$T/m.c" NARDY_OUT="$T/u" > /dev/null 2>&1 || { echo "o21nardy: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21nardy: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	UPDATE=
	umutant "my own log event: still in flight"                's/if (sd == side) inflight = 0; .*$/(void)0;/'
	umutant "the search in the window's task"                  's/ai_task = mv_task_spawn(\&sp);/ai_task = 0;/'
	umutant "the computer's games not counted"                 's/ai_v\[level\]\[r\]++; //'
	umutant "the points not counted"                           's/ai_v\[level\]\[2 + r\] += pts; //;s/v->v\[2 + r\] += pts;//'
	umutant "a false end taken"                                's/if (r == 0) ended(E_FALSE, -1, 0);/(void)0;/'
	umutant "a game of a false end counted"                    's/mismatch = r == 0 || (NS.res \&\& NS.res != r) || how == E_FALSE;/mismatch = 0;/'
	umutant "the colours of the net game not read"             's/me = (rules_of(rl) == 1) ^ sd;/me = sd;/'
	umutant "two throws in a turn"                             's/if (G.rolled || sscanf(t, "roll 6/if (sscanf(t, "roll 6/'
	umutant "a wrong turn played on"                           's/if (!nd_parse(\&G, t)) { broken = 1; continue; }/if (!nd_parse(\&G, t)) continue;/'
	umutant "the steps shown not taken back before the log's"  's/while (nd_undo(\&G)) ;           .*$//'
	umutant "a refused move not told"                          's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"                   's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "the board not turned for black"                   's/static int view(void) { return two_here() ? 0 : me; }/static int view(void) { return 0; }/'
	umutant "where a piece goes not shown"                     's/if (to < 0 || to == last) continue;/continue;/'
	umutant "the spent dice as new"                            's/int v = k \& 1 ? b : a, used = 1;/int v = k \& 1 ? b : a, used = 0;/'
	umutant "the other's last turn not marked"                 's/ == p \&\& n <= 5) rect/ == p \&\& n > 99) rect/'
	umutant "the pieces of a tall point not numbered"          's/if (n > 5) {/if (n > 15) {/'
	umutant "the piece not going on by itself"                 's/G.left\[k\]) >= 0) sel = p; .*$/G.left[k]) >= 0) (void)0;/'
	umutant "the why of the head not told"                     's/why = p == 24 \&\& !G.head ? 2 : 1;/why = 1;/'
	umutant "the wooden set on the modern board"               's/int bd = set == 1,/int bd = set > 0,/'
	umutant "a giving up is one point always"                  's/return !G.p.n\[c\]\[0\] \&\& G.p.n\[c ^ 1\]\[0\] ? 2 : 1;/(void)c; return 1;/'
fi
echo "o21nardy: $n mutants caught"
