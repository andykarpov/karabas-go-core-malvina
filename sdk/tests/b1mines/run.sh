#!/bin/bash
# Б1.8 b1mines: «Сапёр». 1) minecore.c on the PC (minehost.c, ASan), then against broken sources of it (each must
# fail); 2) Mines.mvx in the emulator (minemain.c): frames and games.cfg against ref/ (minecheck.py;
# B1MINES_UPDATE=1 B1MINES_NO_MUTANTS=1 make b1mines: the references written, after a look), then broken mines.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Mines.mvx> <mines rebuild>
# <mines rebuild>: builds Mines.mvx from MINES_SRC=<source> into MINES_OUT=<path without .mvx> (make mines-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1MINES_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
APPD=$SDK/apps/mines
CORE=$APPD/minecore.c
GCFG=$SDK/apps/games/gamecfg.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = minecore.c, $2 = gamecfg.c (default: the real one): the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -DGC_HOST -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$APPD" -iquote "$SDK/apps/games" -o "$T/minehost" "$HERE/minehost.c" "$1" "${2:-$GCFG}" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/minehost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1mines: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Mines.mvx
	rm -f -- "$T"/*_000.png "$O4/mines_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Mines.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-240}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 12000 --quiet --debug-fifo 8 > "$O4/mines_out.txt" 2>&1) || true
	local o=$O4/mines_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1MINES END' "$o")" = 1 ] \
		&& grep -qx 'B1MINES END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/minecheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/mines_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/mines_out.txt" | grep -v '^EMU \|^MINESHOT\|^CFG' | tail -30; cat "$O4/mines_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/mines_fail"; mkdir -p "$O4/mines_fail"; cp "$T"/*.png "$O4/mines_fail/" 2>/dev/null || true; echo "b1mines: FAILED (frames: $O4/mines_fail)"; exit 1; }
grep -c ' ok$' "$O4/mines_out.txt" | sed 's/^/b1mines: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7; do cp "$T/m${k}_000.png" "$O4/mines_m$k.png"; done
echo "b1mines: frames to look at: $O4/mines_m1.png .. m7.png"
grep '^cost:' "$O4/mines_out.txt" | sed 's/^/b1mines: /'
sed 's/^minecheck/b1mines/' "$O4/mines_check.txt"

[ -n "$B1MINES_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on minecore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/minecore.c"
	cmp -s "$CORE" "$T/minecore.c" && { echo "b1mines: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/minecore.c" || r=$?
	[ $r = 2 ] && { echo "b1mines: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1mines: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
gmut() {   # $1 = what, $2 = sed script on apps/games/gamecfg.c: the host checks must fail
	mut_gate "$GCFG" || return 0
	sed "$2" "$GCFG" > "$T/gamecfg.c"
	cmp -s "$GCFG" "$T/gamecfg.c" && { echo "b1mines: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$CORE" "$T/gamecfg.c" || r=$?
	[ $r = 2 ] && { echo "b1mines: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1mines: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on mines.c: Mines.mvx rebuilt
	mut_gate "$APPD/mines.c" || return 0
	sed "$2" "$APPD/mines.c" > "$T/mines.c"
	cmp -s "$APPD/mines.c" "$T/mines.c" && { echo "b1mines: mutation '$1' changed nothing"; exit 1; }
	$REBUILD MINES_SRC="$T/mines.c" MINES_OUT="$T/m" > /dev/null 2>&1 || { echo "b1mines: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1mines: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1mines: $n mutants caught"
