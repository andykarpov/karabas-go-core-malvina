#!/bin/bash
# О59.3 o59tiles: apps/burrow/tilecore.c and the system's inflate on the PC with ASan (tilehost.c) against answers made by
# tools/gate/tiles.py from pages.py's pictures, ~2 s. Then the same against broken sources (MUTANTS=1).
#   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
APP=$SDK/apps/burrow
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
python3 -B "$HERE/mkans.py" "$T"
host() {   # $1 = tilecore.c: tilehost reads each answer as Python does
	gcc -std=c99 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$APP" -I"$SDK/os/include" -I"$HERE" -o "$T/tilehost" "$HERE/tilehost.c" "$1" "$SDK/os/gfx/inflate.c" 2> "$T/cc.log" || return 1
	for k in 1 2 3; do timeout 30 "$T/tilehost" "$T/a$k.bin" > "$T/out$k.txt" 2>&1 && cmp -s "$T/out$k.txt" "$T/a$k.txt" || return 1; done
}
host "$APP/tilecore.c" || { cat "$T/cc.log"; for k in 1 2 3; do diff "$T/a$k.txt" "$T/out$k.txt" | cut -c1-300 | head -20; done; echo "o59tiles: FAILED"; exit 1; }
echo "o59tiles: $(cat "$T"/a?.txt | grep -c '^tile ') tiles, 3 answers ok"
n=0
mutant() {   # $1 = what, $2 = sed script on tilecore.c: tilehost must fail
	mut_gate "$APP/tilecore.c" || return 0
	sed "$2" "$APP/tilecore.c" > "$T/tilecore.c"
	cmp -s "$APP/tilecore.c" "$T/tilecore.c" && { echo "o59tiles: mutation '$1' changed nothing"; exit 1; }
	if host "$T/tilecore.c"; then echo "o59tiles: mutation '$1' NOT caught"; exit 1; fi
	! grep -q 'error:' "$T/cc.log" || { echo "o59tiles: mutation '$1' does not build"; cat "$T/cc.log"; exit 1; }
	n=$((n + 1))
}
mutant "a record read before it is whole"    's/if (n < 6 + z) return 0;/(void)0;/'
mutant "a tile's length not checked"         's/if (n != 8 + 2 \* c + m) return -1;/(void)0;/'
mutant "the places' length not checked"      's/ || n - at - i->nurl != 12u \* i->no) return -1;/) return -1;/'
mutant "the page's rows not limited"         's/ || i->row + i->rows > TC_ROWS) return -1;/) return -1;/; s/if (n - at < m + 2) return -1;/(void)0;/'
mutant "old places of the rows kept"         's/p\[k\].y < y0 || p\[k\].y >= y1/p[k].y != y0 + y1/'
mutant "the places not in their order"       's/before(&q, &p\[j - 1\])/before(\&p[j - 1], \&q)/'
echo "o59tiles: $n mutants caught"
