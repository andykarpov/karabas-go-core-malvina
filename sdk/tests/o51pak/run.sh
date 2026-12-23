#!/bin/bash
# О51 o51pak: apps/games/gamepak.c with os/gfx/mvp.c on the PC (paktest.c, ASan) on every file of pictures packed by
# tools/gamepak.py, and on one of an odd length; then broken sources of gamepak.c (each must fail).   run.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
GP=$SDK/apps/games/gamepak.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
SETS="chess.set checkers.set gomoku.set nardy.set tictac.set cards.deck"
for f in $SETS; do python3 "$SDK/tools/gamepak.py" --check "$O4/$f" "$O4/${f%.*}.pak"; done
head -c 70001 "$O4/chess.set" > "$T/odd.set"
python3 "$SDK/tools/gamepak.py" "$T/odd.set" "$T/odd.pak"
head -c 65536 "$O4/chess.set" > "$T/even.set"         # the last block is a whole one
python3 "$SDK/tools/gamepak.py" "$T/even.set" "$T/even.pak"
build() { gcc -O1 -g -DGP_HOST -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra ${2:--Werror} -iquote "$HERE" -iquote "$SDK/apps/games" \
	-o "$T/t" "$HERE/paktest.c" "$1" "$SDK/os/gfx/mvp.c" 2> "$T/cc.txt"; }
small() { timeout 60 "$T/t" "$T/odd.set" "$T/odd.pak" "$T/x" && timeout 60 "$T/t" "$T/even.set" "$T/even.pak" "$T/x"; }
build "$GP" || { cat "$T/cc.txt"; exit 1; }
small
for f in $SETS; do timeout 100 "$T/t" "$O4/$f" "$O4/${f%.*}.pak" "$T/x"; done
[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on gamepak.c
	mut_gate "$GP" || return 0
	sed "$2; s|\"../../os/gfx/mvp.h\"|\"$SDK/os/gfx/mvp.h\"|" "$GP" > "$T/m.c"
	sed "s|\"../../os/gfx/mvp.h\"|\"$SDK/os/gfx/mvp.h\"|" "$GP" | cmp -s - "$T/m.c" && { echo "o51pak: mutation '$1' changed nothing"; exit 1; }
	build "$T/m.c" -w || { cat "$T/cc.txt"; echo "o51pak: mutation '$1' does not build"; exit 1; }
	small > /dev/null 2>&1 && { echo "o51pak: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "a place inside a block forgotten"      's/(const uint8_t \*)p->out + in, k/(const uint8_t *)p->out, k/'
mutant "read past the end of the file"         's/if (k > p->size - p->at) k = p->size - p->at;//'
mutant "the size not held against the blocks"  's/|| p->size > p->n \* GP_BLOCK || p->size <= (p->n - 1) \* GP_BLOCK//'
mutant "the table not looked through"          's/if (k ? p->off\[k\] <= .*$/if (0) return MV_EINVAL;/'
mutant "the block's size not looked at"        's/|| w != (want + 1) \/ 2/|| (0 \&\& w != (want + 1) \/ 2)/'
mutant "the memory kept"                       's/if (p->off) mv_free(p->off);//'
mutant "no plain file tried"                   's/p->fd = mv_open(plain, MV_O_RDONLY, 0);/p->fd = -2;/'
mutant "a seek in a plain file forgotten"      's/if (p->fd >= 0 \&\& !p->n) mv_seek.*$//'
echo "o51pak: $n mutants caught"
