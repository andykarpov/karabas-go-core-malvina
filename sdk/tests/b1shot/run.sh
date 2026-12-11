#!/bin/bash
# Б1.7 b1shot: «Снимок экрана». 1) shotcore.c on the PC (shothost.c, ASan), then against broken sources of it (each
# must fail); 2) OS-API 73 and Screenshot.mvx in the emulator (shotmain.c): the pictures taken (out of the disk) against
# the emulator's frames, the program's frames and screenshot.cfg against ref/ (shotcheck.py; B1SHOT_UPDATE=1
# B1SHOT_NO_MUTANTS=1 make b1shot: the references written, after a look), then broken shot.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Screenshot.mvx> <Calculator.mvx> <screenshot rebuild>
# <screenshot rebuild>: builds Screenshot.mvx from SS_SRC=<source> into SS_OUT=<path without .mvx> (make screenshot-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; CALC=$5; REBUILD=$6
UPDATE=${B1SHOT_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
APPD=$SDK/apps/screenshot
CORE=$APPD/shotcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = shotcore.c: the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$APPD" -o "$T/shothost" "$HERE/shothost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/shothost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1shot: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Screenshot.mvx
	rm -rf -- "$T"/*_000.png "$T/files" "$O4/shot_check.txt"
	mkdir "$T/files"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Screenshot.mvx
	mcopy -i "$T/disk.img" "$CALC" ::Programs/Calculator.mvx
	mcopy -i "$T/disk.img" "$CALC" ::Programs/Paint.mvx         # stand-ins: started with the file / the folder
	mcopy -i "$T/disk.img" "$CALC" ::Programs/Files.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-240}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-11 18:01:00" --frames 15000 \
		--quiet --debug-fifo 8 > "$O4/shot_out.txt" 2>&1) || true
	local o=$O4/shot_out.txt
	grep '^SHOTFILE ' "$o" | while read -r _ f p; do mcopy -n -i "$T/disk.img" "::$p" "$T/files/$f" 2>/dev/null || true; done
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1SHOT END' "$o")" = 1 ] \
		&& grep -qx 'B1SHOT END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/shotcheck.py" "$o" "$T" "$T/files" "$HERE/ref" $UPDATE > "$O4/shot_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/shot_out.txt" | grep -v '^EMU \|^SHOT\|^SAME\|^CFG' | tail -30; cat "$O4/shot_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/shot_fail"; mkdir -p "$O4/shot_fail"; cp "$T"/*.png "$T"/files/* "$O4/shot_fail/" 2>/dev/null || true; echo "b1shot: FAILED (frames: $O4/shot_fail)"; exit 1; }
grep -c ' ok$' "$O4/shot_out.txt" | sed 's/^/b1shot: /; s/$/ checks ok/'
for k in 1 2 3 4 5; do cp "$T/s${k}_000.png" "$O4/shot_s$k.png"; done
echo "b1shot: frames to look at: $O4/shot_s1.png .. s5.png"
grep '^cost:\|^mem:' "$O4/shot_out.txt" | sed 's/^/b1shot: /'
sed 's/^shotcheck/b1shot/' "$O4/shot_check.txt"

[ -n "$B1SHOT_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on shotcore.c: the host checks must fail
	mut_gate "$CORE" || return 0
	sed "$2" "$CORE" > "$T/shotcore.c"
	cmp -s "$CORE" "$T/shotcore.c" && { echo "b1shot: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/shotcore.c" || r=$?
	[ $r = 2 ] && { echo "b1shot: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1shot: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on shot.c: Screenshot.mvx rebuilt
	mut_gate "$APPD/shot.c" || return 0
	sed "$2" "$APPD/shot.c" > "$T/shot.c"
	cmp -s "$APPD/shot.c" "$T/shot.c" && { echo "b1shot: mutation '$1' changed nothing"; exit 1; }
	$REBUILD SS_SRC="$T/shot.c" SS_OUT="$T/m" > /dev/null 2>&1 || { echo "b1shot: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1shot: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1shot: $n mutants caught"
