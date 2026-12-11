#!/bin/bash
# Б1.1 b1calc: the Calculator. 1) calccore.c on the PC (calchost.c, ASan), then against broken sources of it (each must
# fail); 2) Calculator.mvx in the emulator (calcmain.c): frames and calc.cfg against ref/ (calccheck.py;
# B1CALC_UPDATE=1 B1CALC_NO_MUTANTS=1 make b1calc: the references written, after a look), then broken calc.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Calculator.mvx> <calc rebuild>
# <calc rebuild>: builds Calculator.mvx from CALC_SRC=<source> into CALC_OUT=<path without .mvx> (make calc-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1CALC_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
CORE=$SDK/apps/calc/calccore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = calccore.c: the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/calc" -o "$T/calchost" "$HERE/calchost.c" "$1" -lm 2> "$T/cc.txt" || return 2
	"$T/calchost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1calc: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Calculator.mvx
	rm -f -- "$T"/*_000.png "$O4/calc_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Calculator.mvx
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 9000 --quiet --debug-fifo 8 > "$O4/calc_out.txt" 2>&1) || true
	local o=$O4/calc_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1CALC END' "$o")" = 1 ] \
		&& grep -qx 'B1CALC END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/calccheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/calc_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/calc_out.txt" | grep -v '^EMU \|^CALC' | tail -30; cat "$O4/calc_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/calc_fail"; mkdir -p "$O4/calc_fail"; cp "$T"/*.png "$O4/calc_fail/" 2>/dev/null || true; echo "b1calc: FAILED (frames: $O4/calc_fail)"; exit 1; }
grep -c ' ok$' "$O4/calc_out.txt" | sed 's/^/b1calc: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7; do cp "$T/c${k}_000.png" "$O4/calc_c$k.png"; done
echo "b1calc: frames to look at: $O4/calc_c1.png .. c7.png"
grep '^cost:' "$O4/calc_out.txt" | sed 's/^/b1calc: /'
sed 's/^calccheck/b1calc/' "$O4/calc_check.txt"

[ -n "$B1CALC_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on calccore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/calccore.c"
	cmp -s "$CORE" "$T/calccore.c" && { echo "b1calc: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/calccore.c" || r=$?
	[ $r = 2 ] && { echo "b1calc: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1calc: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on calc.c: Calculator.mvx rebuilt
	mut_gate "$SDK/apps/calc/calc.c" || return 0
	sed "$2" "$SDK/apps/calc/calc.c" > "$T/calc.c"
	cmp -s "$SDK/apps/calc/calc.c" "$T/calc.c" && { echo "b1calc: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CALC_SRC="$T/calc.c" CALC_OUT="$T/m" > /dev/null 2>&1 || { echo "b1calc: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1calc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1calc: $n mutants caught"
