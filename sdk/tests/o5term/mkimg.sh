#!/bin/bash
# О5.3 o5term: the FAT16 image the emulator mounts as BLK: the system fonts, term.mvx, sessprog.mvx, lua.mvx,
# /System/Bin: sh.mvx and the commands (apps/cmd, О5.6); /System/Keymaps/RU.kmap (О6.3: RU is a file now).
#   mkimg.sh <image> <fonts dir> <term.mvx> <sessprog.mvx> <lua.mvx> <sh.mvx> <command.mvx...>
set -e
IMG=$1; FONTS=$2; TERM=$3; SESS=$4; LUA=$5; SHX=$6; shift 6
export TZ=UTC
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5TERM "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Fonts ::System/Bin ::System/Keymaps
mcopy -i "$IMG" "$(dirname "$0")/../../os/locale/keymaps/RU.kmap" ::System/Keymaps/
mcopy -i "$IMG" "$FONTS"/*.mvf ::System/Fonts
mcopy -i "$IMG" "$TERM" ::term.mvx
mcopy -i "$IMG" "$SESS" ::sessprog.mvx
mcopy -i "$IMG" "$LUA" ::lua.mvx
mcopy -i "$IMG" "$SHX" ::System/Bin/sh.mvx
for c in "$@"; do mcopy -i "$IMG" "$c" ::System/Bin/; done
fsck.fat -n "$IMG" >/dev/null
