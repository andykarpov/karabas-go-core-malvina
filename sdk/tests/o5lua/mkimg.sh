#!/bin/bash
# О5.4 o5lua: the FAT16 image: /lua.mvx, the scripts, /System/Lua/mvtest.lua, /System/Bin: sh, cat (io.popen)
#   mkimg.sh <image> <lua.mvx> <scripts dir> <sh.mvx> <tool.mvx (as cat)>
set -e
IMG=$1; LUA=$2; S=$3; SHX=$4; TOOL=$5
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5LUA "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Lua ::System/Bin
mcopy -i "$IMG" "$LUA" ::lua.mvx
mcopy -i "$IMG" "$S"/smoke.lua "$S"/deep.lua "$S"/cost.lua "$S"/mini.lua ::
mcopy -i "$IMG" "$S"/lib/mvtest.lua ::System/Lua
mcopy -i "$IMG" "$SHX" ::System/Bin/sh.mvx
mcopy -i "$IMG" "$TOOL" ::System/Bin/cat.mvx
fsck.fat -n "$IMG" >/dev/null
