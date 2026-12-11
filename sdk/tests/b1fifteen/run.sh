#!/bin/bash
# Б1.8 b1fifteen: «Пятнашки». 1) fifcore.c on the PC (fifhost.c, ASan), then against broken sources of it (each must
# fail); 2) Fifteen.mvx in the emulator (fifmain.c): frames and games.cfg against ref/ (fifcheck.py;
# B1FIFTEEN_UPDATE=1 B1FIFTEEN_NO_MUTANTS=1 make b1fifteen: the references written, after a look), then broken fifteen.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Fifteen.mvx> <fifteen rebuild>
# <fifteen rebuild>: builds Fifteen.mvx from FIFTEEN_SRC=<source> into FIFTEEN_OUT=<path without .mvx> (make fifteen-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1FIFTEEN_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
APPD=$SDK/apps/fifteen
CORE=$APPD/fifcore.c
GCFG=$SDK/apps/games/gamecfg.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = fifcore.c, $2 = gamecfg.c (default: the real one): the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -DGC_HOST -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$APPD" -iquote "$SDK/apps/games" -o "$T/fifhost" "$HERE/fifhost.c" "$1" "${2:-$GCFG}" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/fifhost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1fifteen: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Fifteen.mvx
	rm -f -- "$T"/*_000.png "$O4/fif_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Fifteen.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-240}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O4/fif_out.txt" 2>&1) || true
	local o=$O4/fif_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1FIFTEEN END' "$o")" = 1 ] \
		&& grep -qx 'B1FIFTEEN END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/fifcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/fif_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/fif_out.txt" | grep -v '^EMU \|^FIFSHOT\|^CFG' | tail -30; cat "$O4/fif_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/fif_fail"; mkdir -p "$O4/fif_fail"; cp "$T"/*.png "$O4/fif_fail/" 2>/dev/null || true; echo "b1fifteen: FAILED (frames: $O4/fif_fail)"; exit 1; }
grep -c ' ok$' "$O4/fif_out.txt" | sed 's/^/b1fifteen: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7; do cp "$T/f${k}_000.png" "$O4/fif_f$k.png"; done
echo "b1fifteen: frames to look at: $O4/fif_f1.png .. f7.png"
grep '^cost:' "$O4/fif_out.txt" | sed 's/^/b1fifteen: /'
sed 's/^fifcheck/b1fifteen/' "$O4/fif_check.txt"

[ -n "$B1FIFTEEN_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on fifcore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/fifcore.c"
	cmp -s "$CORE" "$T/fifcore.c" && { echo "b1fifteen: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/fifcore.c" || r=$?
	[ $r = 2 ] && { echo "b1fifteen: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1fifteen: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
gmut() {   # $1 = what, $2 = sed script on apps/games/gamecfg.c: the host checks must fail
	mut_gate "$GCFG" || return 0
	sed "$2" "$GCFG" > "$T/gamecfg.c"
	cmp -s "$GCFG" "$T/gamecfg.c" && { echo "b1fifteen: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$CORE" "$T/gamecfg.c" || r=$?
	[ $r = 2 ] && { echo "b1fifteen: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1fifteen: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on fifteen.c: Fifteen.mvx rebuilt
	mut_gate "$APPD/fifteen.c" || return 0
	sed "$2" "$APPD/fifteen.c" > "$T/fifteen.c"
	cmp -s "$APPD/fifteen.c" "$T/fifteen.c" && { echo "b1fifteen: mutation '$1' changed nothing"; exit 1; }
	$REBUILD FIFTEEN_SRC="$T/fifteen.c" FIFTEEN_OUT="$T/m" > /dev/null 2>&1 || { echo "b1fifteen: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1fifteen: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1fifteen: $n mutants caught"
