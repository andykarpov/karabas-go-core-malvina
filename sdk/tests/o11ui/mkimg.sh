#!/bin/bash
# О11.4 o11ui: the image: the fonts' disk in Russian (font.img) with /System/Bin/lua.mvx, /w: the sketches
# (docs/sketches/o11-lua; snake.lua with math.randomseed first: its food the same each run), events.lua
#   mkimg.sh <image> <font.img> <lua.mvx>
set -e
IMG=$1; FONT=$2; LUA=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SK=$HERE/../../../docs/sketches/o11-lua
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$FONT" "$IMG"
mmd -i "$IMG" ::System/Bin 2>/dev/null || true
mmd -i "$IMG" ::w
mcopy -i "$IMG" "$LUA" ::System/Bin/lua.mvx
{ echo 'math.randomseed(7)   -- o11ui: the food the same each run'; cat "$SK/snake.lua"; } > "$T/snake.lua"
mcopy -i "$IMG" "$SK/counter.lua" "$T/snake.lua" "$HERE/events.lua" ::w/
fsck.fat -n "$IMG" >/dev/null
