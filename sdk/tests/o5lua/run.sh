#!/bin/bash
# О5.4 o5lua: the library lua in the emulator (tests/o5lua/luamain.c and the scripts)
#   run.sh <build dir> <emulator>
set -e
O5=$1; EMU=$2
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$O5/disk.img" "$T/disk.img"
(cd "$T" && timeout "${O5_TIMEOUT:-300}" "$EMU" --load "$O5/o5lua.mvx" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O5/lua_out.txt" 2>&1) || true
o=$O5/lua_out.txt
if ! { ! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|^WRONG \|CRASH' "$o" && [ "$(grep -c '^O5LUA END' "$o")" = 1 ] \
	&& grep -qx 'O5LUA END 0 WRONG' "$o" && grep -qx 'SMOKE END 0 WRONG' "$o" && grep -qx 'DEEP END' "$o" \
	&& grep -qx 'COST END' "$o" && grep -qx 'runaway lua calls: stack overflow' "$o" && grep -qx 'recursive gsub to the limit: stack overflow' "$o" && grep -qx 'KERNEL HALT 0' "$o"; }; then
	grep -v ' ok$\|^ok ' "$o"; echo "o5lua: FAILED"; exit 1
fi
echo "o5lua: $(grep -c ' ok$' "$o") checks ok, smoke.lua $(grep -c '^ok ' "$o") ok"
grep '^cost\|^stack:\|^memory:\|^deep \|^lua calls\|^runaway\|^recursive' "$o" | sed 's/^/o5lua: /'
