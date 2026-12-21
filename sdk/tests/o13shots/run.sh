#!/bin/bash
# О13 o13shots: the book's frames (tests/o13shots/shotmain.c) on the board's image (tests/o6demo/mk_o6_img.sh), in
# Russian (the image as it is) and in English (no locale.cfg, as the testers' build) -> docs/book/img/<lang>/*.png.
# Each program's window checked to appear; not a pixel test (make bookshots again when the look changes).
#   run.sh <build dir> <emulator> <o13shots.mvx> <board image> <docs/book/img>
set -e
OUT=$1; EMU=$2; TEST=$3; IMG=$4; DST=$5
export MTOOLS_SKIP_CHECK=1
ROM=$(cd "$(dirname "$0")/../.." && pwd)/../build/sdk/loader.rom
for L in ru en; do
	T=$(mktemp -d)
	cp "$IMG" "$T/disk.img"
	# the files View and Play are shown with (the image has none since 2026-12-21)
	mkdir -p "$T/m/Pictures" "$T/m/Sounds"
	python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).convert("RGB").crop((0, 40, 1024, 680)).save(sys.argv[2], optimize=True)' "$(dirname "$0")/../../../docs/sketches/o7-media.png" "$T/m/Pictures/screen.png"
	cp "$(dirname "$0")/../o6demo/media/crushing-enemies.mod" "$T/m/Sounds/"
	mcopy -s -o -i "$T/disk.img" "$T/m/Pictures" "$T/m/Sounds" ::Documents/
	[ "$L" = en ] && mdel -i "$T/disk.img" ::System/Settings/locale.cfg
	# О28: the safe mode of the board's own system, by F8 at the boot screen (its window with 12 px around)
	cp "$T/disk.img" "$T/safe.img"
	printf '55 key down 65\n58 key up 65\n700 mouse 390 290 0\n' > "$T/f8"
	timeout 120 "$EMU" --rom "$ROM" --disk "$T/safe.img" --sd2 none --script "$T/f8" --rtc "2026-12-16 10:30:00" \
		--frames 900 --final-shot "$T/safe.png" --quiet > "$OUT/safe_$L.txt" 2>&1 &
	SAFE=$!
	(cd "$T" && timeout "${O13_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 > "$OUT/shots_$L.txt" 2>&1) || true
	o=$OUT/shots_$L.txt
	n=$(grep -c '^BOOKSHOT ' "$o" || true)
	if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" || ! grep -qx 'O13SHOTS END 0 WRONG' "$o" \
		|| ! grep -qx "BOOKLANG $L" "$o" || [ "$(ls "$T"/*_000.png 2>/dev/null | wc -l)" != "$n" ]; then
		grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -30; rm -r -- "${T:?}"; echo "o13shots $L: FAILED"; exit 1
	fi
	wait $SAFE || true
	grep -qx 'safe mode' "$OUT/safe_$L.txt" && [ -s "$T/safe.png" ] || { echo "o13shots $L: no safe mode"; exit 1; }
	mkdir -p "$DST/$L"
	python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).convert("RGB").crop((117, 114, 683, 470)).save(sys.argv[2])' "$T/safe.png" "$DST/$L/safe.png"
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
