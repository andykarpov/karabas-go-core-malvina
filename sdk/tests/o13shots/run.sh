#!/bin/bash
# О13 o13shots: the book's frames (tests/o13shots/shotmain.c) on the board's image (tests/o6demo/mk_o6_img.sh), in
# Russian (the image as it is) and in English (no locale.cfg, as the testers' build) -> docs/book/img/<lang>/*.png.
# Each program's window checked to appear; not a pixel test (make bookshots again when the look changes).
#   run.sh <build dir> <emulator> <o13shots.mvx> <board image> <docs/book/img>
set -e
OUT=$1; EMU=$2; TEST=$3; IMG=$4; DST=$5
export MTOOLS_SKIP_CHECK=1
for L in ru en; do
	T=$(mktemp -d)
	cp "$IMG" "$T/disk.img"
	[ "$L" = en ] && mdel -i "$T/disk.img" ::System/Settings/locale.cfg
	(cd "$T" && timeout "${O13_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 > "$OUT/shots_$L.txt" 2>&1) || true
	o=$OUT/shots_$L.txt
	n=$(grep -c '^BOOKSHOT ' "$o" || true)
	if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" || ! grep -qx 'O13SHOTS END 0 WRONG' "$o" \
		|| ! grep -qx "BOOKLANG $L" "$o" || [ "$(ls "$T"/*_000.png 2>/dev/null | wc -l)" != "$n" ]; then
		grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -30; rm -r -- "${T:?}"; echo "o13shots $L: FAILED"; exit 1
	fi
	mkdir -p "$DST/$L"
	for f in "$T"/*_000.png; do cp "$f" "$DST/$L/$(basename "${f%_000.png}").png"; done
	# a program's frame cut to its windows (BOOKCROP name x0 y0 x1 y1, clipped to the screen)
	grep '^BOOKCROP ' "$o" | while read -r _ n x0 y0 x1 y1; do
		python3 -c 'import sys; from PIL import Image
p, a = sys.argv[1], [int(v) for v in sys.argv[2:]]
Image.open(p).crop((max(a[0], 0), max(a[1], 0), min(a[2], 800), min(a[3], 600))).save(p)' "$DST/$L/$n.png" $x0 $y0 $x1 $y1
	done
	echo "o13shots $L: $(grep -c ' ok$' "$o") checks ok, $n frames -> $DST/$L"
	rm -r -- "${T:?}"
done
