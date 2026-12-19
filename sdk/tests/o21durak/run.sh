#!/bin/bash
# О21.3 o21durak: «Дурак». 1) durcore.c on the PC (durhost.c, ASan): the rules on fixed decks, games of the computer
# against itself (every variant), each seen from both sides over the net, the opened log checked, lies caught, the
# levels' strength, fuzz; then broken copies of durcore.c (each must fail). 2) Durak.mvx in the emulator (durmain.c) with
# the net task against fakesrv.py and durbot (the other player of the net game, on the PC): frames and games.cfg against
# ref/ (durcheck.py; O21DURAK_UPDATE=1 O21DURAK_NO_MUTANTS=1 make o21durak: the references written, after a look).
#   run.sh <build dir> [<O4> <emulator> <kernel test .mvx> <Durak.mvx> <durak rebuild>]
# Then broken copies of durak.c: Durak.mvx rebuilt, the emulator's run must fail.
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/durak/durcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 = durcore.c: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/durak" -o "$T/durhost" "$HERE/durhost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 120 "$T/durhost" "${DURAK_GAMES:-120}" 100 > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep FAIL "$T/host.txt" | head -20; tail -3 "$T/host.txt"; echo "o21durak: the core FAILED"; exit 1; }
grep '^o21durak: wins' "$T/host.txt"
tail -1 "$T/host.txt"

O4=$2; EMU=$3; TEST=$4; APP=$5; REBUILD=$6
UPDATE=${O21DURAK_UPDATE:+--update}
REF=${O21DURAK_REF:-$HERE/ref}   # (another place: frames not yet looked at, the mutants run against them)
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bots() { for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done; return 0; }
passes() {   # $1 = Durak.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/durak_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/durbot" "http://127.0.0.1:$port/api/malvina/game/" join 5 1 1 0 hlb+h > "$O4/durak_bot.txt" 2>&1 & BOT=$!
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mmd -i "$T/disk.img" ::Programs/Games ::System/Games 2>/dev/null || true
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Games/Durak.mvx
	mcopy -o -i "$T/disk.img" "$O4/ships.mvx" ::Programs/Games/Ships.mvx
	mcopy -o -i "$T/disk.img" "$O4/cards.deck" ::System/Games/cards.deck
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 400000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/durak_esp.log" > "$O4/durak_out.txt" 2>&1) || true
	local o=$O4/durak_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && [ "$(grep -c '^O21DURAK END' "$o")" = 1 ] \
		&& grep -qx 'O21DURAK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bots && grep -q '^BOT END [-0-9]* 0 1$' "$O4/durak_bot.txt" && [ "$(grep -c '^BOT END [-0-9]* 1 1$' "$O4/durak_bot.txt")" = 2 ] && grep -qx 'BOT END broke' "$O4/durak_bot.txt" \
		&& python3 "$HERE/durcheck.py" "$o" "$T" "$REF" $UPDATE > "$O4/durak_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$SDK/apps/durak" -iquote "$GAMES" -o "$T/durbot" "$HERE/durbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	s=$SECONDS
	mkdir -p "$REF"
	passes "$APP" || { grep -v ' ok$' "$O4/durak_out.txt" | grep -v '^EMU \|^DURSHOT\|^CFG' | tail -30; tail -n 3 "$O4/durak_bot.txt"; cat "$O4/durak_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/durak_fail"; mkdir -p "$O4/durak_fail"; cp "$T"/*.png "$T/srv.log" "$O4/durak_fail/" 2>/dev/null || true; echo "o21durak: FAILED (frames: $O4/durak_fail)"; exit 1; }
	echo "o21durak: $(grep -c ' ok$' "$O4/durak_out.txt") checks ok in the emulator ($((SECONDS - s)) s); $(tail -1 "$O4/durak_bot.txt")"
	grep '^cost:' "$O4/durak_out.txt" | sed 's/^/o21durak: /'
	cp "$T/carry_000.png" "$O4/durak_carry.png"
	for k in $(seq 15); do cp "$T/d${k}_000.png" "$O4/durak_d$k.png"; done
	echo "o21durak: frames to look at: $O4/durak_d1.png .. d15.png"
	sed 's/^durcheck/o21durak/' "$O4/durak_check.txt"
fi
[ -n "$O21DURAK_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on durcore.c: the host checks must fail
	mut_gate "$CORE" || return 0
	sed "$2" "$CORE" > "$T/durcore.c"
	cmp -s "$CORE" "$T/durcore.c" && { echo "o21durak: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/durcore.c" || r=$?
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21durak: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21durak: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "trumps do not beat"                's/return is_trump(g, b) \&\& !is_trump(g, a);/return 0;/'
mutant "a lower card of the suit covers"   's/return du_rank(g, b) > du_rank(g, a);/return du_rank(g, b) != du_rank(g, a);/'
mutant "no limit of attacks"               's/if (g->nt + k > g->limit || uncovered(g) + k > g->n\[g->def\])/if (0)/'
mutant "any rank thrown in"                's/: !on_table(g, du_rank(g, c\[i\]))) return fail/: 0) return fail/'
mutant "the taker attacks next"            's/g->att = took ? a : d;/g->att = d;/'
mutant "the higher trump attacks"          's/du_rank(g, b) < du_rank(g, a)) att = 1;/du_rank(g, b) > du_rank(g, a)) att = 1;/'
mutant "unseen cards without a count"      's/return un <= g->unseen\[side\];/return 1;/'
mutant "a known claim not checked"         's/if (lowest_trump(g, side) != c) return fail(g, side, DU_E_RULE);/(void)0;/'
mutant "the end check finds no lie"        's/{ g->check\[sides\[i\]\] = DU_V_LIE; return 1; }/return 1;/'
mutant "the one with cards wins"           's/? -1 : !g->n\[0\] ? 0 : 1;/? -1 : !g->n[0] ? 1 : 0;/'
mutant "the trump never taken"             's/^\t\tg->trump_taken = 1;/\t\t(void)0;/'
mutant "a transfer after a cover"          's/if (!(g->rules \& DU_TRANSFER) || g->beaten ||/if (!(g->rules \& DU_TRANSFER) ||/'
mutant "the trump never offered"           's/if (g->n\[s\] < DU_HAND \&\& (g->stock || !g->trump_taken)) return;/if (g->n[s] < DU_HAND \&\& g->stock) return;/'
mutant "the server told the other's turn"  's/w\[0\] = (char)(tn < 0 ? .-. : .0. + tn);/w[0] = (char)(tn < 0 ? 0x2D : 0x31 - tn);/'
mutant "no search at the end"              's/if (level >= 2 \&\& deck_empty(g) \&\& endgame(g, side, out, size)) return 1;/(void)endgame;/'
mutant "a played card stays seen"          's/^\tif (g->where\[c\] == DU_W_UNSEEN) g->unseen\[side\]--;/\t(void)0;/'
mutant "the trump's draw has no wire"      's/if (g->state == DU_DEAL \&\& g->step == 2 \&\& du_turn(g) == side \&\& !strcmp(t, "draw 1")) {/if (0) {/'
umutant() {   # $1 = what, $2 = sed script on durak.c: Durak.mvx rebuilt, the emulator's run must fail
	local src="$SDK/apps/durak/durak.c"
	mut_gate "$src" || return 0
	[ -n "$O21DURAK_MUT" ] && [[ "$1" != *"$O21DURAK_MUT"* ]] && return 0   # (one of them, by its words)
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21durak: mutation '$1' changed nothing"; exit 1; }
	$REBUILD DURAK_SRC="$T/m.c" DURAK_OUT="$T/d" > /dev/null 2>&1 || { echo "o21durak: mutation '$1' does not build"; exit 1; }
	if passes "$T/d.mvx"; then echo "o21durak: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	umutant "my move back in the log: still in flight"  's/if (side == me) inflight = 0;/(void)0;/'
	umutant "a carried card draws the window anew"    's/else if (dragged \&\& scratch \&\& !dirty) drag_draw();/else if (0) (void)0;/'
	umutant "the computer never moves"                's/if (!du_ai(\&G, 1, level, \&rng, t, sizeof t)) return;/return;/'
	umutant "my owed draws not written"               's/if (o == DU_O_DRAW) { snprintf(t, sizeof t, "draw %d"/if (0) { snprintf(t, sizeof t, "draw %d"/'
	umutant "the end's log not checked"               's/du_check(\&G, lp, sd, (int)n);/(void)lp;/'
	umutant "the computer's games not counted"        's/if (won) ai_w\[level\]++; else ai_l\[level\]++;/(void)won;/'
	umutant "a big hand under the button"             's/return (wd <= HANDW ? CW \/ 2 - wd \/ 2 : 14) + i \* st;/return CW \/ 2 - wd \/ 2 + i * st;/'
	umutant "a cover sent as a transfer"              's/du_cover_of(\&G, c) >= 0 \&\& !transfer ? "b %d" : "t %d"/du_cover_of(\&G, c) >= 0 \&\& !transfer ? "t %d" : "t %d"/'
	umutant "a liar's game counted"                    's/if (G.check\[1 - me\] == DU_V_LIE) return;  /(void)0;  /'
	umutant "a given up game counted before the check" 's/if (G.state == DU_END \&\& was != DU_END) ended(); /if (G.state == DU_END \&\& was != DU_END) { ended(); count_end(); }/'
	umutant "the place «перевести» never shown"       's/for (int i = 0; i < k; i++) if (transfer_ok(h\[i\])) return h\[i\];/(void)h;/'
	umutant "a drop on «перевести» taken as a click"   's/card_played(c, was \&\& beside);/card_played(c, 0 \&\& beside);/'
	umutant "a counted game's code not kept"          's/snprintf(done_codes\[0\], sizeof done_codes\[0\], "%s", code);/(void)0;/'
	umutant "an error of a net game left to the next"  's/net = inflight = net_err = mismatch = checked = 0;/net = 0;/'
	umutant "a refused move not told"                 's/if (strcmp(NS.why, "stale")) { net_err = 1;/if (0) { net_err = 1;/'
	umutant "«Сбросить» keeps the score with opponents" 's/^\t\tnscore = 0;/\t\t(void)0;/'
fi
echo "o21durak: $n mutants caught"
