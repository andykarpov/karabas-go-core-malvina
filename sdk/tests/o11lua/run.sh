#!/bin/bash
# О11.2 o11lua: the library script by require "mv" in the emulator (tests/o11lua/luamain.c), then broken copies of
# lib lua's searcher (os/lua/mvlua.c): each a test kernel with that lib lua in its pack, must fail.
#   run.sh <build dir> <emulator> <kernel test .mvx> <disk image> "<make for a mutant: LUALIB_SRC=... LUALIB_OUT=...>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2; TEST=$3; IMG=$4; MKMUT=$5
SRC=$(cd "$(dirname "$0")/../../os/lua" && pwd)/mvlua.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
passes() {   # $1 = the test kernel, $2 = the output
	cp "$IMG" "$T/disk.img"
	(cd "$T" && timeout "${O11_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 > "$2" 2>&1) || true
	! grep -aq 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$2" && [ "$(grep -ac '^O11LUA END' "$2")" = 1 ] \
		&& grep -aqx 'O11LUA END 0 WRONG' "$2" && grep -aqx 'KERNEL HALT 0' "$2"
}
o=$O/o11lua_out.txt
if ! passes "$TEST" "$o"; then grep -av ' ok$' "$o" | grep -av '^EMU ' | tail -30; echo "o11lua: FAILED"; exit 1; fi
echo "o11lua: $(grep -ac ' ok$' "$o") checks ok"
n=0
mutant() {   # $1 = what, $2 = sed script on mvlua.c
	mut_gate "$SRC" || return 0
	sed "$2" "$SRC" > "$T/mvlua.c"
	cmp -s "$SRC" "$T/mvlua.c" && { echo "o11lua: mutation '$1' changed nothing"; exit 1; }
	$MKMUT LUALIB_SRC="$T/mvlua.c" LUALIB_OUT="$T/m" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o11lua: mutation '$1' not built"; exit 1; }
	if passes "$T/m.mvx" "$T/out.txt"; then echo "o11lua: mutation '$1' NOT caught"; exit 1; fi
	grep -aq "^lua -e '' ends well .* ok$" "$T/out.txt" || { echo "o11lua: mutation '$1': lua did not run (the library?)"; exit 1; }
	n=$((n + 1))
}
mutant "the searcher not put in"            's/			lua_rawseti(L, -2, 2);/			lua_pop(L, 1);/'
mutant "the searcher over Lua's files"      's/i >= 2; i--) {/i >= 3; i--) {/'
mutant "the library's slot 2"               's/(lua_CFunction)mv_lib_slot(l, 1)/(lua_CFunction)mv_lib_slot(l, 2)/'
mutant "the library let go at once"        's/		lua_pushcfunction(L, f);$/		mv_lib_close(l); lua_pushcfunction(L, f);/'
echo "o11lua: $n mutants caught"
