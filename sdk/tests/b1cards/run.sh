#!/bin/bash
# Б1.8 b1cards: «Косынка». 1) cardcore.c on the PC (cardhost.c, ASan), then against broken sources of it (each must
# fail); 2) Solitaire.mvx in the emulator (cardmain.c): frames and games.cfg against ref/ (cardcheck.py;
# B1CARDS_UPDATE=1 B1CARDS_NO_MUTANTS=1 make b1cards: the references written, after a look), then broken cards.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Solitaire.mvx> <cards rebuild> <cards.deck>
# <cards rebuild>: builds Solitaire.mvx from CARDS_SRC=<source> into CARDS_OUT=<path without .mvx> (make cards-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; DECK=$6
UPDATE=${B1CARDS_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
APPD=$SDK/apps/cards
CORE=$APPD/cardcore.c
GCFG=$SDK/apps/games/gamecfg.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = cardcore.c, $2 = gamecfg.c (default: the real one): the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -DGC_HOST -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$APPD" -iquote "$SDK/apps/games" -o "$T/cardhost" "$HERE/cardhost.c" "$1" "${2:-$GCFG}" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/cardhost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1cards: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Solitaire.mvx
	rm -f -- "$T"/*_000.png "$O4/cards_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Solitaire.mvx
	mmd -i "$T/disk.img" ::System/Games 2>/dev/null || true
	mcopy -i "$T/disk.img" "$DECK" ::System/Games/cards.deck
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-240}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O4/cards_out.txt" 2>&1) || true
	local o=$O4/cards_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1CARDS END' "$o")" = 1 ] \
		&& grep -qx 'B1CARDS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/cardcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/cards_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/cards_out.txt" | grep -v '^EMU \|^CARDSHOT\|^CFG' | tail -30; cat "$O4/cards_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/cards_fail"; mkdir -p "$O4/cards_fail"; cp "$T"/*.png "$O4/cards_fail/" 2>/dev/null || true; echo "b1cards: FAILED (frames: $O4/cards_fail)"; exit 1; }
grep -c ' ok$' "$O4/cards_out.txt" | sed 's/^/b1cards: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8; do cp "$T/k${k}_000.png" "$O4/cards_k$k.png"; done
echo "b1cards: frames to look at: $O4/cards_k1.png .. k8.png"
grep '^cost:' "$O4/cards_out.txt" | sed 's/^/b1cards: /'
sed 's/^cardcheck/b1cards/' "$O4/cards_check.txt"

[ -n "$B1CARDS_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on cardcore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/cardcore.c"
	cmp -s "$CORE" "$T/cardcore.c" && { echo "b1cards: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/cardcore.c" || r=$?
	[ $r = 2 ] && { echo "b1cards: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1cards: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
gmut() {   # $1 = what, $2 = sed script on apps/games/gamecfg.c: the host checks must fail
	mut_gate "$GCFG" || return 0
	sed "$2" "$GCFG" > "$T/gamecfg.c"
	cmp -s "$GCFG" "$T/gamecfg.c" && { echo "b1cards: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$CORE" "$T/gamecfg.c" || r=$?
	[ $r = 2 ] && { echo "b1cards: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1cards: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on cards.c: Solitaire.mvx rebuilt
	mut_gate "$APPD/cards.c" || return 0
	sed "$2" "$APPD/cards.c" > "$T/cards.c"
	cmp -s "$APPD/cards.c" "$T/cards.c" && { echo "b1cards: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CARDS_SRC="$T/cards.c" CARDS_OUT="$T/m" > /dev/null 2>&1 || { echo "b1cards: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1cards: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1cards: $n mutants caught"
