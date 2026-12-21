#!/bin/bash
# Б1.4 b1paint: the Paint. 1) paintcore.c on the PC (painthost.c, ASan; its BMP read by PIL), then against broken
# sources of it (each must fail); 2) Paint.mvx in the emulator (paintmain.c): frames, paint.cfg and the files it saved
# against ref/ and each other (paintcheck.py; B1PAINT_UPDATE=1 B1PAINT_NO_MUTANTS=1 make b1paint: the references
# written, after a look), then broken paint.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Paint.mvx> <paint rebuild>
# <paint rebuild>: builds Paint.mvx from PAINT_SRC=<source> into PAINT_OUT=<path without .mvx> (make paint-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1PAINT_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
CORE=$SDK/apps/paint/paintcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = paintcore.c: the host checks all pass, its BMP as PIL reads it
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/paint" -o "$T/painthost" "$HERE/painthost.c" "$1" -lm 2> "$T/cc.txt" || return 2
	timeout 20 "$T/painthost" "$T" > "$T/host.txt" 2>&1 || return 1   # a mutant may loop
	python3 - "$T/host.bmp" <<'EOF'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
w = lambda v, b: v << (8 - b) | v >> (2 * b - 8)
want = [(w(x * 31 // 36, 5), w(y * 15, 6), w(31 - x * 31 // 36, 5)) for y in range(5) for x in range(37)]
sys.exit(0 if im.size == (37, 5) and list(im.getdata()) == want else 1)
EOF
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1paint: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"
echo "b1paint: its BMP (37 x 5) read by PIL as written"

mkdir -p "$T/pics"
python3 "$HERE/paintcheck.py" make "$T/pics"
passes() {   # $1 = Paint.mvx
	rm -f -- "$T"/*_000.png "$O4/paint_check.txt"
	rm -rf -- "${T:?}/saved"
	mkdir -p "$T/saved"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::Documents 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Paint.mvx
	mcopy -o -i "$T/disk.img" "$T/pics/pic.png" "$T/pics/big.png" "$T/pics/cut.png" ::Documents/
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 20000 \
		--quiet --debug-fifo 8 > "$O4/paint_out.txt" 2>&1) || true
	mcopy -n -i "$T/disk.img" "::Documents/Untitled.png" "$T/saved/png.png" 2>/dev/null || true
	mcopy -n -i "$T/disk.img" ::first.bmp "$T/saved/b.bmp" 2>/dev/null || true
	local o=$O4/paint_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1PAINT END' "$o")" = 1 ] \
		&& grep -qx 'B1PAINT END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/paintcheck.py" "$o" "$T" "$HERE/ref" "$T/saved" $UPDATE > "$O4/paint_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/paint_out.txt" | grep -v '^EMU \|^PAINT' | tail -30; cat "$O4/paint_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/paint_fail"; mkdir -p "$O4/paint_fail"; cp "$T"/*.png "$O4/paint_fail/" 2>/dev/null || true; echo "b1paint: FAILED (frames: $O4/paint_fail)"; exit 1; }
grep -c ' ok$' "$O4/paint_out.txt" | sed 's/^/b1paint: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9 10 11 12 13 14; do cp "$T/p${k}_000.png" "$O4/paint_p$k.png"; done
echo "b1paint: frames to look at: $O4/paint_p1.png .. p14.png"
grep '^cost:' "$O4/paint_out.txt" | sed 's/^/b1paint: /'
sed 's/^paintcheck/b1paint/' "$O4/paint_check.txt"

[ -n "$B1PAINT_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on paintcore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/paintcore.c"
	cmp -s "$CORE" "$T/paintcore.c" && { echo "b1paint: mutation '$1' changed nothing"; exit 1; }
	cp "$SDK/apps/paint/paintcore.h" "$T/"
	local r=0
	host "$T/paintcore.c" || r=$?
	[ $r = 2 ] && { echo "b1paint: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1paint: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on paint.c: Paint.mvx rebuilt
	mut_gate "$SDK/apps/paint/paint.c" || return 0
	sed "$2" "$SDK/apps/paint/paint.c" > "$T/paint.c"
	cmp -s "$SDK/apps/paint/paint.c" "$T/paint.c" && { echo "b1paint: mutation '$1' changed nothing"; exit 1; }
	cp "$SDK/apps/paint/paintart.h" "$SDK/apps/paint/paintcore.h" "$T/"
	$REBUILD PAINT_SRC="$T/paint.c" PAINT_OUT="$T/m" > /dev/null 2>&1 || { echo "b1paint: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1paint: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1paint: $n mutants caught"
