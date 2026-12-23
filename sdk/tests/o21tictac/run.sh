#!/bin/bash
# О21.9 o21tictac: tictac. 1) ttcore.c and ttai.c on the PC (tthost.c, ASan), the rules against another
# writing of them (ttrules.py), then broken copies of them (each must fail); 2) the same engine on the 68000 in the emulator (ttspeed.c): the same moves as on the PC, its speed and stack.
# 3) TicTac.mvx in the emulator (ttmain.c) with the net task against fakesrv.py and ttbot (the other player, on the
# PC): frames and games.cfg against ref/ (ttcheck.py; O21TICTAC_UPDATE=1 O21TICTAC_NO_MUTANTS=1 make o21tictac: the
# references written, after a look), then broken copies of tictac.c. O21TICTAC_REF=<dir>: other references.
#   run.sh <build dir> [<emulator> <ttspeed.mvx> <O4> <kernel test .mvx> <TicTac.mvx> <tictac rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/tictac/ttcore.c
AI=$SDK/apps/tictac/ttai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 ttcore.c, $2 ttai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/tictac" -o "$T/tthost" "$HERE/tthost.c" "$1" "$2" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/tthost" --rules > "$T/pos.txt" 2>&1 || { cp "$T/pos.txt" "$T/host.txt"; return 1; }
	python3 -I "$HERE/ttrules.py" < "$T/pos.txt" > "$T/rules.txt" || { cp "$T/rules.txt" "$T/host.txt"; return 1; }
	timeout 60 "$T/tthost" "$3" > "$T/host.txt" 2>&1 || return 1
	sed -i "1i$(sed 's/^ttrules/o21tictac/' "$T/rules.txt")" "$T/host.txt"
}
host "$CORE" "$AI" 8 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21tictac: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/tictac" -o "$T/pc" "$HERE/ttspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^TTMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^TTMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'TTSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21tictac: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21tictac: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21tictac: /'
fi
UPDATE=${O21TICTAC_UPDATE:+--update}
REF=${O21TICTAC_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = TicTac.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/tictac_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/ttbot" "http://127.0.0.1:$port/api/malvina/game/" ho+d+b+c+h > "$O4/tictac_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/TicTac.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/tictac_esp.log" > "$O4/tictac_out.txt" 2>&1) || true
	local o=$O4/tictac_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21TICTAC END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep -c '^BOT END' "$O4/tictac_bot.txt")" = 6 ] && grep -q '^BOT END h \(.\) \1$' "$O4/tictac_bot.txt" \
		&& python3 "$HERE/ttcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/tictac_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/tictac" -iquote "$GAMES" -o "$T/ttbot" "$HERE/ttbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/tictac.pak" ::System/Games/tictac.pak
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/tictac_out.txt" | grep -v '^EMU \|^TTSHOT\|^CFG' | tail -40; cat "$O4/tictac_bot.txt" "$O4/tictac_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/tictac_fail"; mkdir -p "$O4/tictac_fail"; cp "$T"/*.png "$T/srv.log" "$O4/tictac_fail/" 2>/dev/null || true; echo "o21tictac: FAILED (frames: $O4/tictac_fail)"; exit 1; }
	echo "o21tictac: $(grep -c ' ok$' "$O4/tictac_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/tictac_out.txt" | sed 's/^/o21tictac: /'
	for k in $(seq 18); do [ ! -f "$T/g${k}_000.png" ] || cp "$T/g${k}_000.png" "$O4/tictac_g$k.png"; done
	for k in $(seq 0 13); do cp "$T/w${k}_000.png" "$O4/tictac_w$k.png"; done
	for k in 1 2 3 4; do cp "$T/d${k}_000.png" "$O4/tictac_d$k.png"; done
	echo "o21tictac: frames to look at: $O4/tictac_g1.png .. g17.png, tictac_w0.png .. w13.png"
	sed 's/^ttcheck/o21tictac/' "$O4/tictac_check.txt"
fi
[ -n "$O21TICTAC_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21tictac: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21tictac: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21tictac: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "a slant not looked at"                          "$CORE" 's/{ 2, 4, 6 } };/{ 2, 4, 7 } };/'
mutant "a full field is won by the last"                "$CORE" 's/? g->side + 1 : full/? g->side + 1 : g->rules \&\& full/;s/return full(g->rules == TT_NINE ? g->won : g->b) ? TT_FULL : TT_PLAY;/return TT_PLAY;/'
mutant "the oldest mark stays"                          "$CORE" 's/if (old >= 0) g->b\[old\] = 0;/(void)old;/'
mutant "the newest but one goes"                        "$CORE" 's/g->log\[g->ply - 6\] : -1/g->log[g->ply - 4] : -1/'
mutant "vanishing without an end"                       "$CORE" 's/return g->ply >= TT_LONG_AT ? TT_LONG : TT_PLAY;/return g->ply > TT_LONG_AT ? TT_LONG : TT_PLAY;/'
mutant "any field may be played in"                     "$CORE" 's/return !g->won\[f\] \&\& (to < 0 || to == f);/(void)to; return !g->won[f];/'
mutant "a won field may be named"                       "$CORE" 's/return f >= 0 \&\& g->won\[f\] ? -1 : f;/return f;/'
mutant "a full field may be named"                      "$CORE" 's/return f >= 0 \&\& g->won\[f\] ? -1 : f;/return f >= 0 \&\& g->won[f] \&\& g->won[f] < 3 ? -1 : f;/'
mutant "a won field not opened again"                   "$CORE" 's/^\tg->won\[m \/ 9\] = 0;$//'
mutant "a mark gone not given back"                     "$CORE" 's/if (old >= 0) g->b\[old\] = (uint8_t)(g->side + 1);/(void)old;/'
mutant "the fields' row: anyone's"                      "$CORE" 's/lines(g->rules == TT_NINE ? g->won : g->b, (g->side ^ 1) + 1, out)/lines(g->rules == TT_NINE ? g->won : g->b, g->rules == TT_NINE ? 1 : (g->side ^ 1) + 1, out)/'
mutant "a row of the text upside down"                  "$CORE" 's/(nine ? 9 - f \/ 3 \* 3 : 3) - q \/ 3)/(nine ? 9 - f \/ 3 * 3 : 1) + (nine ? -(q \/ 3) : q \/ 3))/'
mutant "the computer's marks never go"                  "$AI" 's/if (kind == TT_VANISH \&\& n > 6)/if (kind == TT_VANISH \&\& n > 99)/'
mutant "its own loss is a win"                          "$AI" 's/if (st == WON) v = MATE - ply \* 8;/if (st == WON) v = ply \& 1 ? 0 : MATE - ply * 8;/'
mutant "the positions taken for one another"            "$AI" 's/else for (int i = n > 6 ? n - 6 : 0; i < n; i++)/else for (int i = n > 2 ? n - 2 : 0; i < n; i++)/'
mutant "the value of nine fields for the crosses only"  "$AI" 's/^\tif (P.side) v = -v;$//'
mutant "the stop not asked"                             "$AI" 's/if (halt \&\& \*halt) return 0;//'
mutant "the budget not kept"                            "$AI" 's/if (++nodes >= budget) over = 1;/if (++nodes >= budget * 2) over = 1;/'
umutant() {   # $1 = what, $2 = sed script on tictac.c (or $3): TicTac.mvx rebuilt, the emulator's run must fail
	local src="${3:-$SDK/apps/tictac/tictac.c}" var=TICTAC_SRC
	[ -n "$3" ] && var=GAMEUI_SRC
	mut_gate "$src" || return 0
	[ -n "$O21TICTAC_MUT" ] && [[ "$1" != *"$O21TICTAC_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21tictac: mutation '$1' changed nothing"; exit 1; }
	$REBUILD "$var=$T/m.c" TICTAC_OUT="$T/u" > /dev/null 2>&1 || { echo "o21tictac: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21tictac: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	UPDATE=
	umutant "the buttons hidden after the painting"    '/^\t\tmv_ui_show(u, e_\(yes\|no\), ask_me);$/d;s/^\t\tint end = phase == PH_END;$/&\n\t\tmv_ui_show(u, e_yes, ask_me);\n\t\tmv_ui_show(u, e_no, ask_me);/'
	umutant "a wait given up: the server goes on"      's/return !J.posted || mn_abort();/return 1;/' "$GAMES/gameui.c"
	umutant "the net dialogs do not ask the theme"    's/^\(\t*\)th_take();.*$/\1;/' "$GAMES/gameui.c"
	umutant "a refusal ends the game on the table"     's/^\t\t\tif (r == J_BAD || (r == J_OK .*$/\t\t\tif (r != J_OK \&\& r != J_RUNS) { st = IV_BAD; gu_g->local(); }/' "$GAMES/gameui.c"
	umutant "my move back in the log: still in flight" 's/if (sd == side) inflight = has_pend = 0;/(void)0;/'
	umutant "the search in the window's task"          's/ai_task = mv_task_spawn(&sp);/ai_task = 0;/'
	umutant "a search not given up for a take-back"    's/^\tai_quit();\n\tint n/\tint n/;s/int n = two_here() || G.side != me ? 1 : 2;/int n = 1;/'
	umutant "the computer's games not counted"         's/ai_v\[G.rules\]\[level\]\[r\]++; cfg_write/cfg_write/'
	umutant "a false end taken"                        's/if (r == 0) ended(E_FALSE, -1);/(void)0;/'
	umutant "my draw offer lost"                       's/if (my_offer \&\& !st) strcat(t, " =");/(void)0;/'
	umutant "a refused move not told"                  's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"           's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "a game of a false end counted"                    's/mismatch = r == 0 || (NS.res \&\& NS.res != r) || how == E_FALSE;/mismatch = 0;/'
	umutant "the winning three not marked"                     's/three\[l\[k\]\] = 1;/(void)l;/'
	umutant "the mark that goes not shown"                     's/m == tt_fade(\&G) ? P_PALE : P_FULL/m == -2 ? P_PALE : P_FULL/'
	umutant "the field to play in not shown"                   's/return phase == PH_PLAY \&\& tt_open(\&G, f);/(void)f; return 0;/'
	umutant "a won field without its mark"                     's/if (G.won\[f\] == 1 || G.won\[f\] == 2) pic/if (0) pic/'
	umutant "a move into another field: no word"               's/^\telse why = 1;$//'
	umutant "the pointer's mark leaves a trail"                's/^\tone(s, was);$//'
	umutant "a mark to come while it thinks"                   's/ \&\& !has_pend \&\& can_move() \&\& tt_legal/ \&\& !has_pend \&\& tt_legal/'
	umutant "the last move not marked"                         's/if (m == last \&\& !three/if (m == last - 999 \&\& !three/'
	umutant "the marks in the panel"                           's/whose(s, two_here() ? 0 : me, PY + 318);/whose(s, 0, PY + 318);/'
	umutant "the position set up taken back"                   's/G.ply - G.base >= (/G.ply >= (/;s/G.ply > G.base) tt_unmake/G.ply) tt_unmake/'
	umutant "a wrong move played on"                           's/(m = tt_parse(\&G, t)) < 0) { broken = 1; continue; }/(m = tt_parse(\&G, t)) < 0) continue;/'
fi
echo "o21tictac: $n mutants caught"
