#!/bin/bash
# О21.2 o21ships: «Морской бой». 1) shipcore.c on the PC (shiphost.c, ASan): SHA-256, the fleets, the computer's
# levels, a net game as two machines see its log, a lie, the opponent's bad moves, a replay, fuzz; then broken copies
# of shipcore.c (each must fail). 2) Ships.mvx in the emulator (shipmain.c) with the net task against fakesrv.py and
# shipbot (the other player of the net game, on the PC): frames and games.cfg against ref/ (shipcheck.py;
# O21SHIPS_UPDATE=1 O21SHIPS_NO_MUTANTS=1 make o21ships: the references written, after a look), then broken ships.c.
#   run.sh <build dir> [<O4> <emulator> <kernel test .mvx> <Ships.mvx> <ships rebuild>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/ships/shipcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
host() {   # $1 = shipcore.c: 0 the checks pass, 1 not, 2 not built
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/ships" -o "$T/shiphost" "$HERE/shiphost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/shiphost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep FAIL "$T/host.txt" | head -20; tail -3 "$T/host.txt"; echo "o21ships: the core FAILED"; exit 1; }
grep '^shots' "$T/host.txt" | sed 's/^/o21ships: /'
tail -1 "$T/host.txt"

O4=$2; EMU=$3; TEST=$4; APP=$5; REBUILD=$6
UPDATE=${O21SHIPS_UPDATE:+--update}
APPD=$SDK/apps/ships
GAMES=$SDK/apps/games
export MTOOLS_SKIP_CHECK=1
SRV= BOT=
stop() { for p in $BOT $SRV; do kill "$p" 2>/dev/null || true; wait "$p" 2>/dev/null || true; done; SRV= BOT=; }
trap 'stop; rm -r -- "${T:?}"' EXIT
wait_bots() {   # the bots' ends (each found the other honest); a bot still waiting is stopped
	for _ in $(seq 50); do kill -0 $BOT 2>/dev/null || return 0; sleep 0.1; done
	return 0
}
passes() {   # $1 = Ships.mvx
	stop
	rm -f -- "$T"/*_000.png "$T/port" "$O4/ships_check.txt"
	FAKESRV_SEED=21 python3 -I "$SDK/tests/o21games/fakesrv.py" "$T/srv.log" > "$T/port" & SRV=$!
	for _ in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	local port; port=$(head -1 "$T/port")
	timeout "${O4_TIMEOUT:-300}" "$T/shipbot" "http://127.0.0.1:$port/api/malvina/game/" join 5 1 > "$O4/ships_bot.txt" 2>&1 & BOT=$!
	timeout "${O4_TIMEOUT:-300}" "$T/shipbot" "http://127.0.0.1:$port/api/malvina/game/" invite 7 2 aim > "$O4/ships_bot2.txt" 2>&1 & BOT="$BOT $!"
	echo "$port" > "$T/ports.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/ports.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/Ships.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 40000 --quiet --debug-fifo 8 \
		--esp-net simnet --esp-log "$O4/ships_esp.log" > "$O4/ships_out.txt" 2>&1) || true
	local o=$O4/ships_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && [ "$(grep -c '^O21SHIPS END' "$o")" = 1 ] \
		&& grep -qx 'O21SHIPS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& wait_bots && grep -qx 'BOT END 0 0 1' "$O4/ships_bot.txt" && grep -qx 'BOT END 0 0 1' "$O4/ships_bot2.txt" \
		&& python3 "$HERE/shipcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/ships_check.txt" 2>&1
}
if [ -n "$EMU" ]; then
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -iquote "$APPD" -iquote "$GAMES" -o "$T/shipbot" "$HERE/shipbot.c" \
		"$CORE" "$GAMES/mgnet.c" "$GAMES/mgsess.c" "$GAMES/mg1.c" "$GAMES/mghttp.c" -pthread
	cp "$O4/font.img" "$T/base.img"
	mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
	"$SDK/tests/l10n/add_ru.sh" "$T/base.img"
	s=$SECONDS
	passes "$APP" || { grep -v ' ok$' "$O4/ships_out.txt" | grep -v '^EMU \|^SHIPSHOT\|^CFG' | tail -30; tail -n 3 "$O4/ships_bot.txt" "$O4/ships_bot2.txt"; cat "$O4/ships_check.txt" 2>/dev/null || true
		rm -rf -- "${O4:?}/ships_fail"; mkdir -p "$O4/ships_fail"; cp "$T"/*.png "$O4/ships_fail/" 2>/dev/null || true; echo "o21ships: FAILED (frames: $O4/ships_fail)"; exit 1; }
	echo "o21ships: $(grep -c ' ok$' "$O4/ships_out.txt") checks ok in the emulator ($((SECONDS - s)) s); $(tail -1 "$O4/ships_bot.txt"), $(tail -1 "$O4/ships_bot2.txt")"
	for k in 1 2 3 4 5 6 7 8 9 10; do cp "$T/s${k}_000.png" "$O4/ships_s$k.png"; done
	echo "o21ships: frames to look at: $O4/ships_s1.png .. s10.png"
	sed 's/^shipcheck/o21ships/' "$O4/ships_check.txt"
fi

[ -n "$O21SHIPS_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on shipcore.c: the host checks must fail
	mut_gate "$CORE" || return 0
	sed "$2" "$CORE" > "$T/shipcore.c"
	cmp -s "$CORE" "$T/shipcore.c" && { echo "o21ships: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/shipcore.c" || r=$?
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "o21ships: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "o21ships: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
cmut "ships may touch by the sides"          's/if ((rules \& SH_CORNERS) \&\& dc \&\& dr) continue;     \/\* the corners/if ((rules | 1) \&\& (dc || dr)) continue;     \/* the corners/'
cmut "the corners always allowed"            's/if ((rules \& SH_CORNERS) \&\& dc \&\& dr) continue;     \/\* the corners/if ((rules | 1) \&\& dc \&\& dr) continue;     \/* the corners/'
cmut "the corners never allowed"             's/if ((rules \& SH_CORNERS) \&\& dc \&\& dr) continue;     \/\* the corners/if ((rules \& 0) \&\& dc \&\& dr) continue;     \/* the corners/'
cmut "an opened fleet's hash not checked"    's/if (strcmp(h, g->hash\[s\])) return SH_V_CHEAT;/(void)h;/'
cmut "the answers not checked at the end"    's/if (sh_result(\&g->fleet\[s\], hurt, cell) != g->res_of\[o\]\[i\]) return SH_V_CHEAT;/(void)0;/'
cmut "a hit never shoots again"              's/g->turn = res != SH_R_MISS \&\& (g->rules \& SH_AGAIN) ? sh : side;/g->turn = side;/'
cmut "a hit always shoots again"             's/g->turn = res != SH_R_MISS \&\& (g->rules \& SH_AGAIN) ? sh : side;/g->turn = res != SH_R_MISS ? sh : side;/'
cmut "nothing marked about a killed ship"    's/if (s\[nr \* SH_N + nc\] == SH_UNK) s\[nr \* SH_N + nc\] = SH_AUTO;/(void)s;/'
cmut "a shot at a known cell"                's/if (g->sea\[side\]\[cell\] != SH_UNK) return fail(g, side, SH_E_CELL);/(void)0;/'
cmut "a 4th hit in a row taken"              's/(res == SH_R_HIT \&\& len == 4) ||//'
cmut "the last kill without the fleet"       's/} else if (last \&\& g->me >= 0) { s\[cell\] = SH_UNK; return fail(g, side, SH_E_OPEN); }/}/'
cmut "a shot out of turn"                    's/if (g->pend >= 0 || side != g->turn) return fail(g, side, SH_E_TURN);/if (g->pend >= 0) return fail(g, side, SH_E_TURN);/'
cmut "my own bad move breaks the game"       's/if (g->me < 0 || side != g->me) g->bad = e;/if (side + 1) g->bad = e;/'
cmut "SHA-256: a constant wrong"             's/0x428a2f98, 0x71374491/0x428a2f99, 0x71374491/'
cmut "SHA-256: the length's bits"            's/uint64_t bits = (uint64_t)n \* 8;/uint64_t bits = (uint64_t)n;/'
cmut "strong plays as normal"                's/if (level <= 1) {                               \/\* normal: anywhere/if (level <= 2) {      \/* normal: anywhere/'
cmut "strong: a wounded ship not first"      's/if (!ok || (hits \&\& !through)) continue;/if (!ok) continue;/; s/(hits ? 1 + 50 \* through : 1)/1/'
cmut "easy plays as normal"                  's/if (level <= 0 \&\& !(hits \&\& !rnd(rng, 8))) {/if (level < 0) {/'
cmut "a second hash taken"                   's/if (g->me < 0 || g->state != SH_PLACE || g->hash\[side\]\[0\]) return fail(g, side, SH_E_HASH);/if (g->me < 0 || g->state != SH_PLACE) return fail(g, side, SH_E_HASH);/'
cmut "the second hash: no play"              's/if (g->hash\[o\]\[0\]) { g->state = SH_PLAY; g->turn = 0; }/(void)o;/'
cmut "timeout: the mover wins"               's/g->winner = g->moves ? o : -1;/g->winner = g->moves ? side : -1;/'
cmut "the resigner wins"                     's/^\t\tg->winner = o;$/\t\tg->winner = side;/'
cmut "random fleets not checked"             's/if (sh_fits(f, k, cell % SH_N, cell \/ SH_N, v, rules)) opt\[n++\]/if (rules | 1) opt[n++]/'
mutant() {   # $1 = what, $2 = sed script on ships.c (gameui.c with $3 = ui): Ships.mvx rebuilt, the emulator's run must fail
	local src="$APPD/ships.c" var=SHIPS_SRC
	[ "$3" = ui ] && src="$APPD/../games/gameui.c" && var=GAMEUI_SRC
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/m.c"
	cmp -s "$src" "$T/m.c" && { echo "o21ships: mutation '$1' changed nothing"; exit 1; }
	$REBUILD $var="$T/m.c" SHIPS_OUT="$T/s" > /dev/null 2>&1 || { echo "o21ships: mutation '$1' does not build"; exit 1; }
	if passes "$T/s.mvx"; then echo "o21ships: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
if [ -n "$EMU" ]; then
	mutant "my move back in the log: still in flight"  's/if (side == G.me) inflight = 0;     \/\* my write/(void)0;     \/* my write/'
	mutant "the dialog's choice not taken"           's/else { net_quit_game(); opp = choice; new_local(); }/else { net_quit_game(); new_local(); }/'
	mutant "the computer never shoots"               's/local_shot(1, sh_ai(\&G, 1, level, \&rng));/(void)sh_ai;/'
	mutant "the winner never opens its fleet"        's/if (phase == PH_PLAY || phase == PH_END) net_owe();/if (phase == PH_PLAY) net_owe();/'
	mutant "a paste not checked on the server"       's/edited |= e.key != 0x06;/(void)0;/' ui
	mutant "«Мои партии»: the codes the other way"   's/strcmp(p->code, q->code) <= 0/strcmp(p->code, q->code) >= 0/' ui
	mutant "ui: the code's game not checked"         's/^\t\t\tif (strcmp(JR.r.game, gu_g->id) || !gu_g->rules_ok(JR.r.rules)) {/\t\t\tif (0) {/' ui
	mutant "a ship of one cell turned"               's/if (sh_len\[k\] == 1) return; /(void)0; /'
	mutant "the sight draws the window anew"         's/hover = h; kcur = -1; sea_part(SEA1);/hover = h; kcur = -1; dirty = 1;/'
	mutant "a ship in hand draws the window anew"    's/over = c; sea_part(SEA0);/over = c; dirty = 1;/'
	mutant "a ship in hand not drawn"                's/over = c; sea_part(SEA0);/over = c;/'
	mutant "the sight's sea not copied"              's/^\tmv_copy(s, r.x, r.y, back, &r);/\t(void)s;/'
	mutant "a sea drawn over the curtain"            's/if (!s || phase == PH_NONE || phase == PH_CURTAIN) return;/if (!s) return;/'
	mutant "the end: the opponent lit"               's/int lit_a = phase == PH_END ? 0 : turn_me, lit_b = phase == PH_END || phase == PH_PLACE ? 0 : !turn_me;/int lit_a = turn_me, lit_b = !turn_me;/'
	mutant "«Случайно» ignored"                      's/if (a.id == e_rand) { hand = -1; sh_random(\&pf, G.rules, \&rng); }/if (a.id == e_rand) hand = -1;/'
fi
echo "o21ships: $n mutants caught"