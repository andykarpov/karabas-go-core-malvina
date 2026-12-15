#!/bin/bash
# О5.4 o5lua: the library lua in the emulator (tests/o5lua/luamain.c and the scripts); О10.2: then broken copies of
# lua.mvx's own os/lua/luaprog.c / luabreak.c (Ctrl+C), each must fail.
#   run.sh <build dir> <emulator> "<make for a mutant: LUA_MUT=... LUA_MUT_SRC=... LUA_MUT_OUT=...>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O5=$1; EMU=$2; MKMUT=$3
SRC=$(cd "$(dirname "$0")/../../os/lua" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
passes() {   # $1 = lua.mvx, $2 = the output
	cp "$O5/disk.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::lua.mvx
	(cd "$T" && timeout "${O5_TIMEOUT:-300}" "$EMU" --load "$O5/o5lua.mvx" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$2" 2>&1) || true
	local o=$2
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|^WRONG \|CRASH' "$o" && [ "$(grep -c '^O5LUA END' "$o")" = 1 ] \
	&& grep -qx 'O5LUA END 0 WRONG' "$o" && grep -qx 'SMOKE END 0 WRONG' "$o" && grep -qx 'DEEP END' "$o" \
	&& grep -qx 'COST END' "$o" && grep -qx 'runaway lua calls: stack overflow' "$o" && grep -qx 'recursive gsub to the limit: stack overflow' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
o=$O5/lua_out.txt
if ! passes "$O5/lua.mvx" "$o"; then
	grep -v ' ok$\|^ok ' "$o"; echo "o5lua: FAILED"; exit 1
fi
echo "o5lua: $(grep -c ' ok$' "$o") checks ok, smoke.lua $(grep -c '^ok ' "$o") ok"
grep '^cost\|^stack:\|^memory:\|^deep \|^lua calls\|^runaway\|^recursive' "$o" | sed 's/^/o5lua: /'

n=0
mutant() {   # $1 = what, $2 = luaprog or luabreak, $3 = sed script on it
	mut_gate "$SRC/$2.c" || return 0
	sed "$3" "$SRC/$2.c" > "$T/$2.c"
	cmp -s "$SRC/$2.c" "$T/$2.c" && { echo "o5lua: mutation '$1' changed nothing"; exit 1; }
	$MKMUT LUA_MUT="$2" LUA_MUT_SRC="$T/$2.c" LUA_MUT_OUT="$T/m" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o5lua: mutation '$1' not built"; exit 1; }
	if O5_TIMEOUT=60 passes "$T/m.mvx" "$T/out.txt"; then echo "o5lua: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "Ctrl+C: lua.c's handler never called" luaprog 's/	if (mv_signal_check(MV_SIG_BREAK) \&\& on_int) on_int(SIGINT);/	(void)on_int;/'
mutant "the watch never started"              luaprog 's/		if (the_L) __mv_lua_break_start(the_L, arm);/		(void)arm;/'
mutant "a hook of the program replaced"       luabreak 's/		if (!w.stop \&\& !lua_gethook(w.L)) w.arm(w.L);/		if (!w.stop) w.arm(w.L);/'
mutant "the watch arms nothing"               luabreak 's/		if (!w.stop \&\& !lua_gethook(w.L)) w.arm(w.L);/		(void)0;/'
echo "o5lua: $n mutants caught"
