#!/bin/bash
# О6.1 o6apps: the FAT16 image for "Все программы…": the system fonts, /System/Apps.mvx, /Programs with ten
# programs (Paint and Clock with their icons, the terminal without, a long name, Clock copied six times: three
# rows of 48, two of 32) and a file that is not MVX2 named .mvx.
#   mkimg.sh <image> <fonts dir> <apps.mvx> <paint.mvx> <clock.mvx> <term.mvx> <long.mvx>
set -e
IMG=$1; FONTS=$2; APPS=$3; PAINT=$4; CLOCK=$5; TERM=$6; LONG=$7
export TZ=UTC
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O6APPS "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts ::Programs
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$APPS" ::System/Apps.mvx
mcopy -i "$IMG" "$PAINT" ::Programs/Paint.mvx
mcopy -i "$IMG" "$CLOCK" ::Programs/Clock.mvx
mcopy -i "$IMG" "$TERM" ::Programs/Terminal.mvx
mcopy -i "$IMG" "$LONG" ::Programs/Long.mvx
for k in 1 2 3 4 5 6; do mcopy -i "$IMG" "$CLOCK" "::Programs/Clock$k.mvx"; done
T=$(mktemp)
for k in 1 2 3 4 5 6 7 8; do printf 'not a program, a text longer than the header\n'; done > "$T"
mcopy -i "$IMG" "$T" ::Programs/Broken.mvx
rm -f -- "${T:?}"
fsck.fat -n "$IMG" >/dev/null
