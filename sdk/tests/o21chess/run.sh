#!/bin/bash
# О21.4 o21chess: chess. 1) chesscore.c and chessai.c on the PC (chhost.c, ASan), then broken copies of them (each must
# fail); 2) the same engine on the 68000 in the emulator (chspeed.c): the same moves as on the PC, its speed and stack.
#   run.sh <build dir> [<emulator> <chspeed.mvx>]
set -e
. "$(dirname "$0")/../mutgate.sh"
mkdir -p "$1"; B=$(cd "$1" && pwd)
EMU=$2; SPEED=$3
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
echo "o21chess: $n mutants caught"
