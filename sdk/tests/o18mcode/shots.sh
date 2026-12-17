#!/bin/bash
# О18 o18shots: Malvina Code's frames (tests/o18mcode/shotmain.c) on the board's image (tests/o6demo/mk_o6_img.sh), in
# Russian (the image as it is) and in English (no locale.cfg) -> <build dir>/<lang>/*.png, cut to the Terminal's window.
# Not a pixel test: frames to look at.
#   shots.sh <build dir> <emulator> <o18shots.mvx> <board image>
set -e
OUT=$1; EMU=$2; TEST=$3; IMG=$4
export MTOOLS_SKIP_CHECK=1
for L in ru en; do
	T=$(mktemp -d)
	cp "$IMG" "$T/disk.img"
	[ "$L" = en ] && mdel -i "$T/disk.img" ::System/Settings/locale.cfg
	(cd "$T" && timeout "${O18_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 > "$OUT/shots_$L.txt" 2>&1) || true
	o=$OUT/shots_$L.txt
	n=$(grep -c '^MCODESHOT ' "$o" || true)
	if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|not typed' "$o" || ! grep -qx 'O18SHOTS END 0 WRONG' "$o" \
		|| ! grep -qx "MCODELANG $L" "$o" || [ "$(ls "$T"/*_000.png 2>/dev/null | wc -l)" != "$n" ]; then
		grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -30; rm -r -- "${T:?}"; echo "o18shots $L: FAILED"; exit 1
	fi
	mkdir -p "$OUT/$L"
	for f in "$T"/*_000.png; do cp "$f" "$OUT/$L/$(basename "${f%_000.png}").png"; done
	grep '^MCODECROP ' "$o" | while read -r _ nm x0 y0 x1 y1; do
		python3 -c 'import sys; from PIL import Image
p, a = sys.argv[1], [int(v) for v in sys.argv[2:]]
Image.open(p).crop((max(a[0], 0), max(a[1], 0), min(a[2], 800), min(a[3], 600))).save(p)' "$OUT/$L/$nm.png" $x0 $y0 $x1 $y1
	done
	echo "o18shots $L: $(grep -c ' ok$' "$o") checks ok, $n frames -> $OUT/$L"
	rm -r -- "${T:?}"
done
