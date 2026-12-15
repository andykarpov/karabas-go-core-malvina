#!/bin/bash
# О11.4 o11ui: the image: the fonts' disk in Russian (font.img) with /System/Bin/lua.mvx, /w: the sketches
# (docs/sketches/o11-lua; snake.lua with math.randomseed first: its food the same each run), events.lua
# (О11.5: term.mvx, basic.mvx and the term --run programs)
#   mkimg.sh <image> <font.img> <lua.mvx> <term.mvx> <basic.mvx>
set -e
IMG=$1; FONT=$2; LUA=$3; TERMX=$4; BAS=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SK=$HERE/../../../docs/sketches/o11-lua
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$FONT" "$IMG"
mmd -i "$IMG" ::System/Bin 2>/dev/null || true
mmd -i "$IMG" ::w
mcopy -i "$IMG" "$LUA" ::System/Bin/lua.mvx
mcopy -i "$IMG" "$TERMX" ::System/Bin/term.mvx
mcopy -i "$IMG" "$BAS" ::System/Bin/basic.mvx
{ echo 'math.randomseed(7)   -- o11ui: the food the same each run'; cat "$SK/snake.lua"; } > "$T/snake.lua"
mcopy -i "$IMG" "$SK/counter.lua" "$T/snake.lua" "$HERE/events.lua" "$HERE"/{win.lua,win.bas,none.lua,hi.lua,err.lua,code3.lua} ::w/
[ -n "${O11UI_TERM_ONLY:-}" ] && { : > "$T/term.only"; mcopy -i "$IMG" "$T/term.only" ::w/; }   # run.sh's term mutants
fsck.fat -n "$IMG" >/dev/null
