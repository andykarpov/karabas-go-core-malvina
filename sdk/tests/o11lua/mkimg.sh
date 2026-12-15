#!/bin/bash
# О11.2 o11lua: the FAT16 image: /lua.mvx, /System/Lua/hello.lua (a Lua module of the disk: the searchers after the OS's)
#   mkimg.sh <image> <lua.mvx>
set -e
IMG=$1; LUA=$2
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O11LUA "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Lua
mcopy -i "$IMG" "$LUA" ::lua.mvx
echo 'return 42' > "$T/hello.lua"
mcopy -i "$IMG" "$T/hello.lua" ::System/Lua/hello.lua
fsck.fat -n "$IMG" >/dev/null
