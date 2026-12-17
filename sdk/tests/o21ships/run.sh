#!/bin/bash
# О21.2 o21ships: «Морской бой». 1) shipcore.c on the PC (shiphost.c, ASan): SHA-256, the fleets, the computer's
# levels, a net game as two machines see its log, a lie, the opponent's bad moves, a replay, fuzz; then broken copies
# of shipcore.c (each must fail).
#   run.sh <build dir>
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
echo "o21ships: $n mutants caught"
