#!/bin/bash
# О4.8: the board's SD images (FAT16 16 MB, the fonts in /System/Fonts, AUTORUN.MVX = the program):
#   /malvina_o4gfx.img, /malvina_o4wm.img, /malvina_o4font.img - the tests that need no input: the DEBUG
#   console = the emulator's (build/o4board/*_emu.txt, made here), "... END 0 WRONG", "KERNEL HALT 0";
#   /malvina_o4demo.img - the desktop to use (o4demo, no checks, runs until a reset).
# -> build/o4board/
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
O4=$SDK/../build/sdk/o4
OUT=$SDK/../build/o4board
EMU=$SDK/../src/emu/build/malvina-emu
make -s -C "$SDK" "$O4/o4gfx.mvx" "$O4/o4wm.mvx" "$O4/o4font.mvx" "$O4/o4demo.mvx" "$O4/font.img" >/dev/null
mkdir -p "$OUT"
export MTOOLS_SKIP_CHECK=1
for t in o4gfx o4wm o4font o4demo; do
	img=$OUT/malvina_$t.img
	rm -f -- "$img"
	cp "$O4/font.img" "$img"
	mcopy -i "$img" "$O4/$t.mvx" ::AUTORUN.MVX
	fsck.fat -n "$img" >/dev/null
	if [ $t != o4demo ]; then            # what the board's console must say (a copy of the image: it may write)
		cp "$img" "$OUT/run.img"
		(cd "$OUT" && "$EMU" --load "$O4/$t.mvx" --disk "$OUT/run.img" --frames 3000 --quiet --debug-fifo 8 > "$OUT/${t}_emu.txt" 2>&1) || true
		rm -f -- "$OUT/run.img" "$OUT"/*_000.png
		grep -q 'END 0 WRONG' "$OUT/${t}_emu.txt" && grep -qx 'KERNEL HALT 0' "$OUT/${t}_emu.txt" || { echo "mk_o4_img: $t fails on the emulator"; exit 1; }
	fi
	echo "mk_o4_img: $img"
done
