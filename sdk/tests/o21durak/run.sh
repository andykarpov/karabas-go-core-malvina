#!/bin/bash
# О21.3 o21durak: «Дурак». 1) durcore.c on the PC (durhost.c, ASan): the rules on fixed decks, games of the computer
# against itself (every variant), each seen from both sides over the net, the opened log checked, lies caught, the
# levels' strength, fuzz; then broken copies of durcore.c (each must fail).
#   run.sh <build dir>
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
echo "o21durak: $n mutants caught"
