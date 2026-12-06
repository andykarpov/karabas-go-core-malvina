#!/bin/bash
# О6.1 o6sys: the FAT16 image the emulator mounts as BLK: the system fonts, /Programs with three programs
# (two with their own icons, the terminal without), a file that is not MVX2 named .mvx, a directory named
# .mvx, a text file; no /System/Apps.mvx, Files.mvx, Settings.mvx (their items grey).
#   mkimg.sh <image> <fonts dir> <paint.mvx> <clock.mvx> <term.mvx>
set -e
IMG=$1; FONTS=$2; PAINT=$3; CLOCK=$4; TERM=$5
export TZ=UTC
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O6SYS "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts ::Programs ::Programs/Dir.mvx
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$PAINT" ::Programs/Paint.mvx
mcopy -i "$IMG" "$CLOCK" ::Programs/Clock.mvx
mcopy -i "$IMG" "$TERM" ::Programs/Terminal.mvx
T=$(mktemp)
for k in 1 2 3 4 5 6 7 8; do printf 'not a program, a text longer than the header\n'; done > "$T"
mcopy -i "$IMG" "$T" ::Programs/Broken.mvx
mcopy -i "$IMG" "$T" ::Programs/readme.txt
rm -f -- "${T:?}"
fsck.fat -n "$IMG" >/dev/null
