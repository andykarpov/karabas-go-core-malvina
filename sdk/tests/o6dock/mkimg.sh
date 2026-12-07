#!/bin/bash
# О6.1 o6dock: the FAT16 image the emulator mounts as BLK: the system fonts, /Programs (two programs with their own
# icons) and /System/Settings/dock.cfg: a remark, two pins, a missing file, the first again in other letters.
#   mkimg.sh <image> <fonts dir> <paint.mvx> <clock.mvx>
set -e
IMG=$1; FONTS=$2; PAINT=$3; CLOCK=$4
export TZ=UTC
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O6DOCK "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts ::System/Settings ::Programs
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$PAINT" ::Programs/Paint.mvx
mcopy -i "$IMG" "$CLOCK" ::Programs/Clock.mvx
T=$(mktemp)
printf '# pinned by hand\npin = /disk/Programs/Clock.mvx\npin = /disk/Programs/Missing.mvx\n  pin=/disk/programs/CLOCK.mvx\npin = /disk/Programs/Paint.mvx\n' > "$T"
mcopy -i "$IMG" "$T" ::System/Settings/dock.cfg
rm -f -- "${T:?}"
fsck.fat -n "$IMG" >/dev/null
