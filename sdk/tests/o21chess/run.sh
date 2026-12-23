#!/bin/bash
# О21.4 o21chess: chess. 1) chesscore.c and chessai.c on the PC (chhost.c, ASan), then broken copies of them (each must
# fail); 2) the same engine on the 68000 in the emulator (chspeed.c): the same moves as on the PC, its speed and stack.
# 3) Chess.mvx in the emulator (chmain.c) with the net task against fakesrv.py and chbot (the other player, on the PC):
# frames and games.cfg against ref/ (chcheck.py; O21CHESS_UPDATE=1 O21CHESS_NO_MUTANTS=1 make o21chess: the references
# written, after a look), then broken copies of chess.c. O21CHESS_REF=<dir>: other references; O21CHESS_MUT=<words>.
#   run.sh <build dir> [<emulator> <chspeed.mvx> <O4> <kernel test .mvx> <Chess.mvx> <chess rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3; O4=$4; TEST=$5; APP=$6; REBUILD=$7
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/chess/chesscore.c
AI=$SDK/apps/chess/chessai.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 chesscore.c, $2 chessai.c, $3 games of the levels: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/chess" -o "$T/chhost" "$HERE/chhost.c" "$1" "$2" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/chhost" "$3" > "$T/host.txt" 2>&1 || return 1
}
host "$CORE" "$AI" 8 || { cat "$T/cc.txt"; tail -20 "$T/host.txt"; echo "o21chess: the core FAILED"; exit 1; }
cat "$T/host.txt"

if [ -n "$EMU" ]; then
	gcc -std=c99 -O2 -Wall -Wextra -Werror -iquote "$SDK/apps/chess" -o "$T/pc" "$HERE/chspeed.c" "$CORE" "$AI"
	"$T/pc" | grep '^CHMOVE' > "$T/pc.txt"
	(cd "$T" && timeout 200 "$EMU" --load "$SPEED" --frames 60000 --quiet --debug-fifo 8 > "$B/speed.txt" 2>&1) || true
	grep '^CHMOVE' "$B/speed.txt" > "$T/emu.txt" || true
	if grep -q 'DEBUG FIFO\|PANIC\|CRASH' "$B/speed.txt" || ! grep -qx 'CHSPEED END 0' "$B/speed.txt" || ! cmp -s "$T/pc.txt" "$T/emu.txt"; then
		diff "$T/pc.txt" "$T/emu.txt" | head; tail -5 "$B/speed.txt"; echo "o21chess: the 68000 plays otherwise than the PC: FAILED"; exit 1
	fi
	echo "o21chess: $(wc -l < "$T/emu.txt") moves of the 68000 as on the PC"
	grep '^cost:' "$B/speed.txt" | sed 's/^/o21chess: /'
fi
UPDATE=${O21CHESS_UPDATE:+--update}
REF=${O21CHESS_REF:-$HERE/ref}
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bot() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Chess.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/chess_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/chbot" "http://127.0.0.1:$port/api/malvina/game/" mo+d+b+c+h > "$O4/chess_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Chess.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/chess_esp.log" > "$O4/chess_out.txt" 2>&1) || true
	local o=$O4/chess_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O21CHESS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bot && [ "$(grep '^BOT END' "$O4/chess_bot.txt" | cut -d' ' -f3,4 | tr -d ' \n')" = "m1odddb1cdh1" ] \
		&& python3 "$HERE/chcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/chess_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/chess" -iquote "$GAMES" -o "$T/chbot" "$HERE/chbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	mmd -i "$T/base.img" ::Programs/Games ::System/Games 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	mcopy -o -i "$T/base.img" "$O4/chess.pak" ::System/Games/chess.pak
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/chess_out.txt" | grep -v '^EMU \|^CHSHOT\|^CFG' | tail -40; cat "$O4/chess_bot.txt" "$O4/chess_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/chess_fail"; mkdir -p "$O4/chess_fail"; cp "$T"/*.png "$T/srv.log" "$O4/chess_fail/" 2>/dev/null || true; echo "o21chess: FAILED (frames: $O4/chess_fail)"; exit 1; }
	echo "o21chess: $(grep -c ' ok$' "$O4/chess_out.txt") checks ok in the emulator ($((SECONDS - s)) s)"
	grep '^cost:' "$O4/chess_out.txt" | sed 's/^/o21chess: /'
	for k in $(seq 16); do [ ! -f "$T/c${k}_000.png" ] || cp "$T/c${k}_000.png" "$O4/chess_c$k.png"; done
	echo "o21chess: frames to look at: $O4/chess_c1.png .. c16.png"
	sed 's/^chcheck/o21chess/' "$O4/chess_check.txt"
fi
[ -n "$O21CHESS_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the file, $3 = sed script on it: the host checks must fail
	mut_gate "$2" || return 0
	sed "$3" "$2" > "$T/m.c"
	cmp -s "$2" "$T/m.c" && { echo "o21chess: mutation '$1' changed nothing"; exit 1; }
	local r=0
	if [ "$2" = "$CORE" ]; then host "$T/m.c" "$AI" 0 || r=$?; else host "$CORE" "$T/m.c" 0 || r=$?; fi
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21chess: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21chess: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "castling through an attacked square"  "$CORE" 's/if (sh \&\& !ch_attacked(g, k + 1, foe))/if (sh)/'
mutant "castling out of a check"              "$CORE" 's/if ((sh || lg) \&\& !ch_attacked(g, k, foe))/if (sh || lg)/'
mutant "a taken rook leaves the right"        "$CORE" 's/ \& keep\[m.to\]);/);/'
mutant "the pawn taken in passing stays"      "$CORE" 's/at = m.fl \& CH_F_EP ? m.to ^ 0x10 : m.to;/at = m.to;/'
mutant "a pin not seen"                       "$CORE" 's/ \&\& !(ch_att\[119 + m.from - k\] \& (A_B | A_R))) return 1;/) return 1;/'
mutant "no under-promotion"                   "$CORE" 's/q >= CH_N; q--/q >= CH_Q; q--/'
mutant "any passed square is another position" "$CORE" 's/if ((!((m.to + 1) \& 0x88) \&\& g->b\[m.to + 1\] == foe).*$/ep = (m.from + m.to) >> 1; (void)foe;/'
mutant "twice is three times"                 "$CORE" 's/ch_same(g) >= 2/ch_same(g) >= 1/'
mutant "a pawn's move counts to the 50"       "$CORE" 's/if ((p \& 7) == CH_P) g->half = 0;//'
mutant "the 50 moves before the mate"         "$CORE" 's/if (!ch_legal(g, l)) return ch_check(g) ? CH_MATE : CH_STALE;/if (g->half >= 100) return CH_FIFTY;\n\t&/'
mutant "bishops of two colours are a draw"    "$CORE" 's/c != col) return 0;/c != col) return 1;/'
mutant "a pinned piece in the notation"       "$CORE" 's/int n = ch_legal(g, l), same = 0/int n = ch_gen(g, l, 0), same = 0/'
mutant "a piece's slot lost"                  "$CORE" 's/g->slot\[last\] = g->slot\[s\];//'
mutant "the pawns' key not kept"              "$CORE" 's/if ((p \& 7) == CH_P) g->pk ^= c->lo;/if ((p \& 7) == CH_N) g->pk ^= c->lo;/'
mutant "the value of one side only"           "$AI" 's/if (g->side) { mg = -mg; eg = -eg; }//'
mutant "a mate's length lost"                 "$AI" 's/return chk ? -MATE + ply : 0;/return chk ? -MATE : 0;/'
mutant "stalemate taken for a mate"           "$AI" 's/return chk ? -MATE + ply : 0;/return chk ? 0 : -MATE + ply;/'
mutant "the stop not asked"                   "$AI" 's/if (halt \&\& \*halt) return 0;//'
mutant "the budget not kept"                  "$AI" 's/if (++nodes >= budget) over = 1;/if (++nodes >= budget * 2) over = 1;/'
mutant "the book off its line"                "$AI" 's/if (k < g->ply || !\*p) continue;/if (!*p) continue;/'
mutant "the book in a position set up"        "$AI" 's/if (g->first || g->ply > 15) return 0;/if (g->ply > 15) return 0;/'
umutant() {   # $1 = what, $2 = sed script on chess.c: Chess.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/chess/chess.c"
	mut_gate "$src" || return 0
	[ -n "$O21CHESS_MUT" ] && [[ "$1" != *"$O21CHESS_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21chess: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CHESS_SRC="$T/m.c" CHESS_OUT="$T/u" > /dev/null 2>&1 || { echo "o21chess: mutation '$1' does not build"; exit 1; }
	if passes "$T/u.mvx"; then echo "o21chess: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	UPDATE=
	umutant "my move back in the log: still in flight" 's/if (sd == side) inflight = has_pend = 0;/(void)0;/'
	umutant "the search in the window's task"          's/ai_task = mv_task_spawn(&sp);/ai_task = 0;/'
	umutant "a search not given up for a take-back"    's/^\tai_quit();\n\tint n/\tint n/;s/int n = two_here() || G.side != me ? 1 : 2;/int n = 1;/'
	umutant "the computer's games not counted"         's/ai_v\[level\]\[r\]++; cfg_write/cfg_write/'
	umutant "a false end taken"                        's/if (r == 0) ended(E_FALSE, -1);/(void)0;/'
	umutant "a game of a false end counted"            's/ || how == E_FALSE;/;/;s/mismatch = r == 0 ||/mismatch =/'
	umutant "my draw offer lost"                       's/if (my_offer \&\& !st) strcat(t, " =");/(void)0;/'
	umutant "always a queen"                           's/(uint8_t)(CH_Q - k), 0 }/CH_Q, 0 }/'
	umutant "a turned board's clicks"                  's/return view() ? r << 4 | (7 - f) : (7 - r) << 4 | f;/return (7 - r) << 4 | f;/'
	umutant "a drag moves nothing"                     's/if (q != from \&\& q >= 0 \&\& can_move()) try_move(from, q);/(void)q;/'
	umutant "a dragged piece leaves a trail"           's/^\t\tif (x < ox + SQ \&\& ox < x + SQ.*$/\t\t(void)oy;/'
	umutant "a refused move not told"                  's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "a counted game's code not kept"           's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "a wrong move played on"                   's/|| !ch_parse(\&G, t, \&m)) { broken = 1; continue; }/|| !ch_parse(\&G, t, \&m)) continue;/'
	umutant "the king in check not shown"              's/ch_check(\&G) ? G.sq\[G.side\]\[0\] : -1/0 ? 0 : -1/'
fi
echo "o21chess: $n mutants caught"
