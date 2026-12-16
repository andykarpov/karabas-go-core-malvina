#!/bin/bash
# О11.3 o11lang: Lua's module mv on the PC (tests/o11lang/host.c with os/script mvscript.c lmv.c lmvl.c over the fake
# machine tests/o10lang/msb_fake.c, Lua 5.4.9 with 32-bit integers as on the machine): each cases/NAME.lua (stdin
# cases/NAME.in, the windows' events cases/NAME.ev, the terminal's keys cases/NAME.keys, files cases/NAME.d, the
# fake's clock at the start cases/NAME.clock) gives cases/NAME.out (the machine's calls, the output, the errors,
# "exit N"); then the mutants (mutants.txt), each must make a case fail.
#   run.sh <build dir> [--update]    --update: write the .out files (look at them before committing)
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; UPD=$2
HERE=$(cd "$(dirname "$0")" && pwd)
LUA=$HERE/../../lua/src
SCRIPT=$HERE/../../os/script
FAKE=$HERE/../o10lang/msb_fake.c
mkdir -p "$B/lua"
if [ ! -f "$B/lua/.ok" ] || [ "$LUA/luaconf.h" -nt "$B/lua/.ok" ]; then   # as o10lang's
	cp "$LUA"/*.c "$LUA"/*.h "$B/lua/"
	sed -i 's/^\(#define LUAI_MAXSTACK[[:space:]]*\)1000000$/\120000/; s/^#define LUA_INT_DEFAULT[[:space:]]*LUA_INT_LONGLONG/#define LUA_INT_DEFAULT LUA_INT_INT/' "$B/lua/luaconf.h"
	grep -q 'LUA_INT_DEFAULT LUA_INT_INT' "$B/lua/luaconf.h"
	(cd "$B/lua" && for f in $(ls *.c | grep -v '^lua\.c$\|^luac\.c$'); do cc -O1 -w -DLUAI_MAXCCALLS=100 -c "$f" -o "${f%.c}.o"; done)
	ar rcs "$B/lua/liblua.a" "$B"/lua/*.o
	touch "$B/lua/.ok"
fi
CFLAGS="-std=c99 -D_DEFAULT_SOURCE -O1 -g -Wall -Wextra -Wno-sign-compare -I$B/lua"
build() {   # build <out> <os/script dir> [extra flags]
	cc $CFLAGS $3 -I"$2" -o "$1" "$HERE/host.c" "$FAKE" "$2/mvscript.c" "$2/lmv.c" "$2/lmvl.c" "$B/lua/liblua.a" -lm
}
build "$B/luahost" "$SCRIPT" "-Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined"
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cases() {   # cases <luahost> [say]: 0 all as their .out
	local bad=0 f n in evs keys
	for f in "$HERE"/cases/*.lua; do
		n=$(basename "$f" .lua)
		rm -rf -- "${T:?}/w" && mkdir "$T/w"
		[ -d "$HERE/cases/$n.d" ] && cp -r "$HERE/cases/$n.d/." "$T/w/"
		in=/dev/null; [ -f "$HERE/cases/$n.in" ] && in=$HERE/cases/$n.in
		evs=/dev/null; [ -f "$HERE/cases/$n.ev" ] && evs=$HERE/cases/$n.ev
		keys=; [ -f "$HERE/cases/$n.keys" ] && keys=$(cat "$HERE/cases/$n.keys")
		clock=; [ -f "$HERE/cases/$n.clock" ] && clock=$(cat "$HERE/cases/$n.clock")   # the fake's clock at the start
		(cd "$T/w" && cp "$f" . && { BASIC_EVENTS=$evs MV_KEYS=$keys MV_CLOCK=$clock timeout 20 "$1" "$n.lua" < "$in" 2>&1 | head -c 100000; echo "exit ${PIPESTATUS[0]}"; }) > "$T/$n.got" || true
		if [ -n "$UPD" ]; then cp "$T/$n.got" "$HERE/cases/$n.out"; continue; fi
		if ! cmp -s "$T/$n.got" "$HERE/cases/$n.out"; then
			bad=$((bad + 1))
			[ -n "$2" ] && { echo "o11lang: $n differs:"; diff "$HERE/cases/$n.out" "$T/$n.got" | head -20; }
		fi
	done
	return $bad
}
if ! cases "$B/luahost" say; then echo "o11lang: FAILED"; exit 1; fi
[ -n "$UPD" ] && { echo "o11lang: .out written"; exit 0; }
echo "o11lang: $(ls "$HERE"/cases/*.lua | wc -l) programs as expected"
n=0; missed=0
while IFS=$'\t' read -r file expr name; do
	[ -z "$file" ] && continue
	case "$file" in \#*) continue;; esac
	mut_gate "$SCRIPT/$file" || continue
	rm -rf -- "${T:?}/m" && mkdir -p "$T/m"
	cp "$SCRIPT"/*.c "$SCRIPT"/*.h "$T/m/"
	sed -i "$expr" "$T/m/$file"
	if cmp -s "$SCRIPT/$file" "$T/m/$file"; then echo "o11lang: mutant '$name' changed nothing"; missed=$((missed + 1)); continue; fi
	n=$((n + 1))
	if CFLAGS="-std=c99 -D_DEFAULT_SOURCE -O1 -w -I$B/lua" build "$T/mut" "$T/m" 2>/dev/null && cases "$T/mut"; then
		echo "o11lang: mutant not caught: $name"; missed=$((missed + 1))
	fi
done < "$HERE/mutants.txt"
[ "$missed" = 0 ] || { echo "o11lang: FAILED ($missed mutants)"; exit 1; }
echo "o11lang: $n mutants caught"
