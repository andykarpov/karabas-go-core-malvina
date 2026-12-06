#!/bin/bash
# О5.3 o5term: the FAT16 image the emulator mounts as BLK: the system fonts, term.mvx, sessprog.mvx, lua.mvx.
#   mkimg.sh <image> <fonts dir> <term.mvx> <sessprog.mvx> <lua.mvx>
set -e
IMG=$1; FONTS=$2; TERM=$3; SESS=$4; LUA=$5
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5TERM "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$TERM" ::term.mvx
mcopy -i "$IMG" "$SESS" ::sessprog.mvx
mcopy -i "$IMG" "$LUA" ::lua.mvx
fsck.fat -n "$IMG" >/dev/null
