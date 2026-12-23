#!/bin/bash
# О6.1 o6sys: the FAT16 image the emulator mounts as BLK: the system fonts, /Programs with three programs
# (two with their own icons, the terminal without), a file that is not MVX2 named .mvx, a directory named
# .mvx, a text file; Б1.9: a directory Games with a program (a submenu), in it a directory with a program (not shown:
# one level only), a directory Tools (Latin: before «Игры») with a program; О44: groups
# written in the programs (byte 47 of the header): Net.mvx "internet", the terminal one unknown here (200: none), the program in
# Tools "internet" too (its directory wins); no /System/Apps.mvx, Files.mvx, Settings.mvx (their items grey).
#   mkimg.sh <image> <fonts dir> <paint.mvx> <clock.mvx> <term.mvx>
set -e
IMG=$1; FONTS=$2; PAINT=$3; CLOCK=$4; TERM=$5
export TZ=UTC
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O6SYS "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts ::Programs ::Programs/Dir.mvx ::Programs/Games ::Programs/Games/Deep ::Programs/Tools
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$PAINT" ::Programs/Paint.mvx
mcopy -i "$IMG" "$CLOCK" ::Programs/Clock.mvx
mcopy -i "$IMG" "$CLOCK" ::Programs/Games/Clock.mvx
mcopy -i "$IMG" "$PAINT" ::Programs/Games/Deep/Paint.mvx
grouped() {      # $1 a program, $2 its group, $3 a name in the image
	local t; t=$(mktemp)
	python3 -c 'import sys; b = bytearray(open(sys.argv[1], "rb").read()); b[47] = int(sys.argv[2]); open(sys.argv[3], "wb").write(b)' "$1" "$2" "$t"
	mcopy -i "$IMG" "$t" "::Programs/$3"
	rm -f -- "${t:?}"
}
grouped "$PAINT" 1 Tools/Paint.mvx
grouped "$CLOCK" 1 Net.mvx
T0=$(mktemp)                                      # the terminal has an icon of its own since: here without it (the common one)
python3 -c 'import sys; b = bytearray(open(sys.argv[1], "rb").read()); b[56:60] = bytes(4); b[47] = 200; open(sys.argv[2], "wb").write(b)' "$TERM" "$T0"
mcopy -i "$IMG" "$T0" ::Programs/Terminal.mvx
rm -f -- "${T0:?}"
T=$(mktemp)
for k in 1 2 3 4 5 6 7 8; do printf 'not a program, a text longer than the header\n'; done > "$T"
mcopy -i "$IMG" "$T" ::Programs/Broken.mvx
mcopy -i "$IMG" "$T" ::Programs/readme.txt
rm -f -- "${T:?}"
fsck.fat -n "$IMG" >/dev/null
