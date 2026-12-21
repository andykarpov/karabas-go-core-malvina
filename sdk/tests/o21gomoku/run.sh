#!/bin/bash
# О21.7 o21gomoku: gomoku. 1) gmcore.c and gmai.c on the PC (gmhost.c, ASan), the rules of renju against another
# writing of them (gmrules.py), then broken copies of them (each must fail); 2) the same engine on the 68000 in the emulator (gmspeed.c): the same moves as on the PC, its speed and stack.
# 3) Gomoku.mvx in the emulator (gmmain.c) with the net task against fakesrv.py and gmbot (the other player, on the
# PC): frames and games.cfg against ref/ (gmcheck.py; O21GOMOKU_UPDATE=1 O21GOMOKU_NO_MUTANTS=1 make o21gomoku: the
# references written, after a look), then broken copies of gomoku.c. O21GOMOKU_REF=<dir>: other references.
#   run.sh <build dir> [<emulator> <gmspeed.mvx> <O4> <kernel test .mvx> <Gomoku.mvx> <gomoku rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/gomoku/gmcore.c
AI=$SDK/apps/gomoku/gmai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 gmcore.c, $2 gmai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/gomoku" "-DAI=\"$2\"" -o "$T/gmhost" "$HERE/gmhost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/gmhost" --rules > "$T/pos.txt" 2>&1 || { cp "$T/pos.txt" "$T/host.txt"; return 1; }
	python3 -I "$HERE/gmrules.py" < "$T/pos.txt" > "$T/rules.txt" || { cp "$T/rules.txt" "$T/host.txt"; return 1; }
	timeout 60 "$T/gmhost" "$3" > "$T/host.txt" 2>&1 || return 1
	sed -i "1i$(sed 's/^gmrules/o21gomoku/' "$T/rules.txt")" "$T/host.txt"
}
host "$CORE" "$AI" 8 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21gomoku: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/gomoku" -o "$T/pc" "$HERE/gmspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^GMMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^GMMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'GMSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21gomoku: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21gomoku: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21gomoku: /'
fi
UPDATE=${O21GOMOKU_UPDATE:+--update}
REF=${O21GOMOKU_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Gomoku.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/gomoku_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/gmbot" "http://127.0.0.1:$port/api/malvina/game/" ho+d+b+c+h > "$O4/gomoku_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Gomoku.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/gomoku_esp.log" > "$O4/gomoku_out.txt" 2>&1) || true
	local o=$O4/gomoku_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21GOMOKU END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep -c '^BOT END' "$O4/gomoku_bot.txt")" = 6 ] && grep -q '^BOT END h \(.\) \1$' "$O4/gomoku_bot.txt" \
		&& python3 "$HERE/gmcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/gomoku_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/gomoku" -iquote "$GAMES" -o "$T/gmbot" "$HERE/gmbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/gomoku.set" ::System/Games/gomoku.set
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/gomoku_out.txt" | grep -v '^EMU \|^GMSHOT\|^CFG' | tail -40; cat "$O4/gomoku_bot.txt" "$O4/gomoku_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/gomoku_fail"; mkdir -p "$O4/gomoku_fail"; cp "$T"/*.png "$T/srv.log" "$O4/gomoku_fail/" 2>/dev/null || true; echo "o21gomoku: FAILED (frames: $O4/gomoku_fail)"; exit 1; }
	echo "o21gomoku: $(grep -c ' ok$' "$O4/gomoku_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/gomoku_out.txt" | sed 's/^/o21gomoku: /'
	for k in $(seq 17); do [ ! -f "$T/g${k}_000.png" ] || cp "$T/g${k}_000.png" "$O4/gomoku_g$k.png"; done
	echo "o21gomoku: frames to look at: $O4/gomoku_g1.png .. g17.png"
	sed 's/^gmcheck/o21gomoku/' "$O4/gomoku_check.txt"
fi
[ -n "$O21GOMOKU_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21gomoku: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21gomoku: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21gomoku: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "six is nothing by the first rules"    "$CORE" 's/if (exact ? n == 5 : n >= 5) return 1;/if (exact ? n == 5 : n == 5) return 1;/'
mutant "six wins by the second"               "$CORE" 's/if (exact ? n == 5 : n >= 5) return 1;/if (exact ? n >= 5 : n >= 5) return 1;/'
mutant "renju's white as black"               "$CORE" 's/rules == GM_RENJU \&\& !c)/rules == GM_RENJU)/'
mutant "a slant not looked at"                "$CORE" 's/DIR\[4\] = { 1, 16, 17, 15 }/DIR[4] = { 1, 16, 17, 17 }/'
mutant "a four open at both ends is two"      "$CORE" 's/return n == 4 \&\& f == 2 ? 1 : f;/(void)n; return f;/'
mutant "two fours in a line are one"          "$CORE" 's/return n == 4 \&\& f == 2 ? 1 : f;/(void)n; return f == 2 ? 1 : f;/'
mutant "a three to a forbidden point"         "$CORE" 's/if (!gm_ban(b, p)) return 1;/return 1;/'
mutant "a three that would be six"            "$CORE" 's/if (b\[x\[0\] + d\] == 1 || b\[x\[1\] - d\] == 1) continue;//'
mutant "five does not go before six"          "$CORE" 's/if (n == 5) return GM_OK;/if (n == 5 \&\& k == 0) return GM_OK;/'
mutant "a full board: not over"               "$CORE" 's/if (g->base + g->ply >= GM_MAX) return GM_FULL;//'
mutant "only forbidden points left: not over" "$CORE" 's/return GM_NONE;/return GM_PLAY;/'
mutant "the row: its stone for each line"     "$CORE" 's/if (p != q || !own) out/(void)own, out/'
mutant "the text a row off above nine"        "$CORE" 's/n = 10 + \*s++/n = 9 + *s++/'
mutant "the stone's far side not kept"        "$AI" 's/for (int s = 0; s < 2; s++, d = -d) {/for (int s = 0; s < 1; s++, d = -d) {/'
mutant "a taken stone's point not counted in" "$AI" 's/{ \*l->sh = l->s; \*l->at = l->o; }/*l->sh = l->s;/'
mutant "the window's six is a five"           "$AI" 's/if (n == 5 || (n > 5 \&\& !exact)) best/if (n >= 5) (void)exact, best/'
mutant "fours while the other makes five"     "$AI" 's/if (FIVES(s ^ 1)) { /if (0) { /'
mutant "the value of one side only"           "$AI" 's/- TOT(s ^ 1))/- TOT(1))/'
mutant "renju's bans not asked"               "$AI" 's/return rules != GM_RENJU || s || !gm_ban(b, q);/(void)q; (void)s; return 1;/'
mutant "no win by fours"                      "$AI" 's/if (q->fours) {/if (q->fours > 99) {/'
mutant "the stop not asked"                   "$AI" 's/if (halt \&\& \*halt) return 0;//'
mutant "the budget not kept"                  "$AI" 's/if (++nodes >= budget) over = 1;/if (++nodes >= budget * 2) over = 1;/'
umutant() {   # $1 = what, $2 = sed script on gomoku.c: Gomoku.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/gomoku/gomoku.c"
	mut_gate "$src" || return 0
	[ -n "$O21GOMOKU_MUT" ] && [[ "$1" != *"$O21GOMOKU_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21gomoku: mutation '$1' changed nothing"; exit 1; }
	$REBUILD GOMOKU_SRC="$T/m.c" GOMOKU_OUT="$T/u" > /dev/null 2>&1 || { echo "o21gomoku: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21gomoku: mutation '$1' NOT caught"; exit 1; fi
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
	umutant "the rules of the net game not read"       's/int k0 = rules_of(rl, \&wh);/int k0 = (rules_of(rl, \&wh), GM_RENJU);/'
	umutant "the six not marked"                       's/five\[l\[n\]\] = 1;/(void)l;/'
	umutant "forbidden points not marked"              's/nban += ban\[q\] = /nban += /'
	umutant "a forbidden point taken"                  's/if (gm_legal(\&G, q)) play(q);/if (1) play(q);/'
	umutant "the pointer's stone leaves a trail"       's/^\tone(s, was);$//'
	umutant "a stone to come while it thinks"          's/ \&\& !has_pend \&\& can_move()) pic/ \&\& !has_pend) pic/'
	umutant "the last move not marked"                 's/if (q == last \&\& !five\[q\]) {/if (0 \&\& last) {/'
	umutant "the stones' colours in the panel"         's/whose(s, two_here() ? 0 : me, PY + 318);/whose(s, 0, PY + 318);/'
	umutant "the number of a move from the start"      's/(long)(G.base \/ 2 + ln + 1)/(long)(ln + 1)/;s/long n = (long)(G.base + i);/long n = (long)i;/'
	umutant "a refused move not told"                  's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"           's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "a wrong move played on"                   's/(m = gm_parse(\&G, t)) < 0) { broken = 1; continue; }/(m = gm_parse(\&G, t)) < 0) continue;/'
fi
echo "o21gomoku: $n mutants caught"
