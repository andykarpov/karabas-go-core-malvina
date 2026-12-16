#!/bin/bash
# О10.1 o10lang: BASIC on the PC (tests/o10lang/host.c with apps/basic lex.c tr.c rt.c, Lua 5.4.9 with 32-bit
# integers as on the machine): each cases/NAME.bas (stdin cases/NAME.in) gives cases/NAME.out (its output, its
# errors and "exit N"); then the mutants of apps/basic (mutants.txt), each must make a case fail.
#   run.sh <build dir> [--update]    --update: write the .out files (look at them before committing)
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; UPD=$2
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/basic
LUA=$HERE/../../lua/src
SCRIPT=$HERE/../../os/script
mkdir -p "$B/lua"
# Lua once: luaconf as the machine's (LUAI_MAXSTACK 20000) but int (32 bits) for lua_Integer, double numbers
if [ ! -f "$B/lua/.ok" ] || [ "$LUA/luaconf.h" -nt "$B/lua/.ok" ]; then
	cp "$LUA"/*.c "$LUA"/*.h "$B/lua/"
	sed -i 's/^\(#define LUAI_MAXSTACK[[:space:]]*\)1000000$/\120000/; s/^#define LUA_INT_DEFAULT[[:space:]]*LUA_INT_LONGLONG/#define LUA_INT_DEFAULT LUA_INT_INT/' "$B/lua/luaconf.h"
	grep -q 'LUA_INT_DEFAULT LUA_INT_INT' "$B/lua/luaconf.h"
	(cd "$B/lua" && for f in $(ls *.c | grep -v '^lua\.c$\|^luac\.c$'); do cc -O1 -w -DLUAI_MAXCCALLS=100 -c "$f" -o "${f%.c}.o"; done)
	ar rcs "$B/lua/liblua.a" "$B"/lua/*.o
	touch "$B/lua/.ok"
fi
CFLAGS="-std=c99 -D_DEFAULT_SOURCE -O1 -g -Wall -Wextra -Wno-sign-compare -I$B/lua"
build() {   # build <out> <src dir> [extra flags]
	local sc=${4:-$SCRIPT}   # О10.3: os/script (mvscript, the module mv) over the fake machine (msb_fake.c)
	cc $CFLAGS $3 -I"$2" -I"$sc" -o "$1" "$HERE/host.c" "$HERE/sys_host.c" "$HERE/msb_fake.c" "$2/lex.c" "$2/tr.c" "$2/rt.c" \
		"$2/repl.c" "$2/basui.c" "$sc/mvscript.c" "$sc/lmv.c" "$sc/lmvl.c" "$B/lua/liblua.a" -lm
}
build "$B/basichost" "$SRC" "-Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined"
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cases() {   # cases <basichost>: 0 all as their .out
	local bad=0 f n in args
	for f in "$HERE"/cases/*.bas; do
		n=$(basename "$f" .bas)
		rm -rf -- "${T:?}/w" && mkdir "$T/w"
		in=/dev/null; [ -f "$HERE/cases/$n.in" ] && in=$HERE/cases/$n.in
		args=(a1 "два"); [ -f "$HERE/cases/$n.args" ] && read -r -a args < "$HERE/cases/$n.args"
		[ -d "$HERE/cases/$n.d" ] && cp -r "$HERE/cases/$n.d/." "$T/w/"
		mem=; [ -f "$HERE/cases/$n.mem" ] && mem=$(cat "$HERE/cases/$n.mem")   # Lua's memory limit, bytes
		evs=/dev/null; [ -f "$HERE/cases/$n.ev" ] && evs=$HERE/cases/$n.ev   # О10.3: the windows' events (msb_fake.c)
		(cd "$T/w" && cp "$f" . && { BASIC_EVENTS=$evs BASIC_MEM=$mem timeout 20 "$1" "$n.bas" "${args[@]}" < "$in" 2>&1; echo "exit $?"; }) > "$T/$n.got" || true
		if [ -n "$UPD" ]; then cp "$T/$n.got" "$HERE/cases/$n.out"; continue; fi
		if ! cmp -s "$T/$n.got" "$HERE/cases/$n.out"; then
			bad=$((bad + 1))
			[ -n "$2" ] && { echo "o10lang: $n differs:"; diff "$HERE/cases/$n.out" "$T/$n.got" | head -20; }
		fi
	done
	for f in "$HERE"/cases/*.repl; do        # the dialogue: basic without a file, the lines from NAME.repl
		n=$(basename "$f" .repl)
		rm -rf -- "${T:?}/w" && mkdir "$T/w"
		[ -d "$HERE/cases/$n.d" ] && cp -r "$HERE/cases/$n.d/." "$T/w/"
		(cd "$T/w" && { timeout 20 "$1" < "$f" 2>&1; echo "exit $?"; }) > "$T/$n.got" || true
		if [ -n "$UPD" ]; then cp "$T/$n.got" "$HERE/cases/$n.out"; continue; fi
		if ! cmp -s "$T/$n.got" "$HERE/cases/$n.out"; then
			bad=$((bad + 1))
			[ -n "$2" ] && { echo "o10lang: $n differs:"; diff "$HERE/cases/$n.out" "$T/$n.got" | head -20; }
		fi
	done
	for f in "$HERE"/cases/*.syn; do         # translation errors: snippets split by @@ lines
		n=$(basename "$f" .syn)
		timeout 20 "$1" -s "$f" > "$T/$n.got" 2>&1 || true
		if [ -n "$UPD" ]; then cp "$T/$n.got" "$HERE/cases/$n.out"; continue; fi
		if ! cmp -s "$T/$n.got" "$HERE/cases/$n.out"; then
			bad=$((bad + 1))
			[ -n "$2" ] && { echo "o10lang: $n differs:"; diff "$HERE/cases/$n.out" "$T/$n.got" | head -20; }
		fi
	done
	return $bad
}
export BASIC_CAT=$SRC/ru.cat
if ! cases "$B/basichost" say; then echo "o10lang: FAILED"; exit 1; fi
[ -n "$UPD" ] && { echo "o10lang: .out written"; exit 0; }
echo "o10lang: $(ls "$HERE"/cases/*.bas | wc -l) programs, $(ls "$HERE"/cases/*.repl | wc -l) dialogues, $(( $(cat "$HERE"/cases/*.syn | grep -c '^@@') + $(ls "$HERE"/cases/*.syn | wc -l) )) texts for the translator as expected"
n=0; missed=0
while IFS=$'\t' read -r file expr name; do
	[ -z "$file" ] && continue
	case "$file" in \#*) continue;; esac
	orig=$SRC/$file; case "$file" in script/*) orig=$SCRIPT/${file#script/};; esac   # О10.3: os/script's too
	mut_gate "$orig" || continue
	rm -rf -- "${T:?}/m" && mkdir -p "$T/m/script"
	cp "$SRC"/*.c "$SRC"/*.h "$T/m/"
	cp "$SCRIPT"/*.c "$SCRIPT"/*.h "$T/m/script/"
	sed -i "$expr" "$T/m/$file"
	if cmp -s "$orig" "$T/m/$file"; then echo "o10lang: mutant '$name' changed nothing"; missed=$((missed + 1)); continue; fi
	n=$((n + 1))
	if CFLAGS="-std=c99 -D_DEFAULT_SOURCE -O1 -w -I$B/lua" build "$T/mut" "$T/m" "" "$T/m/script" 2>/dev/null && cases "$T/mut"; then
		echo "o10lang: mutant not caught: $name"; missed=$((missed + 1))
	fi
done < "$HERE/mutants.txt"
[ "$missed" = 0 ] || { echo "o10lang: FAILED ($missed mutants)"; exit 1; }
echo "o10lang: $n mutants caught"
