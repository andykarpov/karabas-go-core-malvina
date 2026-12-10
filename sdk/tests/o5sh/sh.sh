#!/bin/bash
# О5.5 o5sh: the shell's language on the PC (tests/o5sh/shhost.c), then mutants of apps/sh/{parse,expand,glob}.c:
# each must make a check fail.
#   sh.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
B=$1
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/sh
mkdir -p "$B"
CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -I$SRC"
$CC -o "$B/shhost" "$HERE/shhost.c" "$SRC/parse.c" "$SRC/expand.c" "$SRC/glob.c" -Wl,--wrap=malloc,--wrap=realloc
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/d"
if ! "$B/shhost" "$T/d" > "$B/shhost.txt"; then cat "$B/shhost.txt"; echo "sh: FAILED"; exit 1; fi
tail -1 "$B/shhost.txt" | sed 's/, 0 WRONG//'
$CC -I"$HERE/../../apps/term" -o "$B/edhost" "$HERE/edhost.c" "$SRC/edit.c" "$HERE/../../apps/term/vt.c"
if ! "$B/edhost" > "$B/edhost.txt"; then cat "$B/edhost.txt"; echo "sh: FAILED (the editor)"; exit 1; fi
tail -1 "$B/edhost.txt" | sed 's/, 0 WRONG//'
# mutants: file|sed expression|name
n=0; missed=0
while IFS='|' read -r file expr name; do
	[ -z "$file" ] && continue
	mut_gate "$SRC/$file" || continue      # О9.8 (tests/mutgate.sh)
	mkdir -p "$T/m"
	cp "$SRC"/*.c "$SRC"/*.h "$T/m/"
	sed -i "$expr" "$T/m/$file"
	if cmp -s "$SRC/$file" "$T/m/$file"; then echo "sh: mutant '$name' changed nothing"; missed=$((missed + 1)); continue; fi
	n=$((n + 1))
	rm -rf -- "${T:?}/d" && mkdir "$T/d"
	if cc -std=c99 -D_DEFAULT_SOURCE -O1 -w -I"$T/m" -o "$T/mut" "$HERE/shhost.c" "$T/m/parse.c" "$T/m/expand.c" "$T/m/glob.c" -Wl,--wrap=malloc,--wrap=realloc 2>/dev/null \
		&& bash -c 'timeout 10 "$0" "$1" > /dev/null 2>&1' "$T/mut" "$T/d" 2>/dev/null \
		&& cc -std=c99 -D_DEFAULT_SOURCE -O1 -w -I"$T/m" -I"$HERE/../../apps/term" -o "$T/mute" "$HERE/edhost.c" "$T/m/edit.c" "$HERE/../../apps/term/vt.c" 2>/dev/null \
		&& bash -c 'timeout 10 "$0" > /dev/null 2>&1' "$T/mute" 2>/dev/null; then
		echo "sh: mutant not caught: $name"; missed=$((missed + 1))
	fi
done < "$HERE/mutants.txt"
[ "$missed" = 0 ] || { echo "sh: FAILED ($missed mutants)"; exit 1; }
echo "sh: $n mutations of the language and the editor caught"
