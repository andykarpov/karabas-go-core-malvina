#!/bin/bash
# О5.6 o5cmdhost: the commands that are plain POSIX (apps/cmd) built and run on the PC against cases.sh, then
# mutants of them: each must make a case fail.
#   cmd.sh <build dir>
set -e
mkdir -p "$1"; B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/cmd
PROGS="echo cat head wc ls mkdir rm cp mv grep find tail more touch rmdir pwd basename dirname sleep true false"
CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror"
build() {   # source dir, out dir
	mkdir -p "$2"
	for p in $PROGS; do $CC -I"$1" -o "$2/$p" "$1/$p.c" "$1/cmd.c" "$1/tree.c" 2>&1 || return 1; done
}
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cases() {   # the commands' dir, verbose (1): the number of failed cases
	local C=$1 v=$2 bad=0 n=0
	rm -rf -- "${T:?}/w" && mkdir "$T/w"
	t() {
		n=$((n + 1))
		local got code
		got=$(cd "$T/w" && umask 022 && C=$C TZ=UTC timeout 10 bash -c "$2" 2>&1) && code=0 || code=$?
		if [ "$got" != "$3" ] || [ "$code" != "${4:-0}" ]; then
			bad=$((bad + 1))
			[ "$v" = 1 ] && { echo "WRONG $1 (code $code, want ${4:-0})"; diff <(echo "$3") <(echo "$got") | sed 's/^/   /'; }
		fi
		return 0
	}
	pushd "$T/w" > /dev/null
	umask 022
	source "$HERE/cases.sh"
	popd > /dev/null
	[ "$v" = 1 ] && echo "o5cmdhost: $n cases, $bad wrong"
	return $bad
}
build "$SRC" "$B/host" || { echo "o5cmdhost: FAILED (build)"; exit 1; }
cases "$B/host" 1 > "$B/host.txt" || { cat "$B/host.txt"; echo "o5cmdhost: FAILED"; exit 1; }
tail -1 "$B/host.txt" | sed 's/, 0 wrong//'
n=0; missed=0
while IFS= read -r line; do   # file|sed expression (may hold '|')|name
	[ -z "$line" ] && continue
	file=${line%%|*}; rest=${line#*|}; name=${rest##*|}; expr=${rest%|*}
	rm -rf -- "${T:?}/m" && mkdir "$T/m" && cp "$SRC"/*.c "$SRC"/*.h "$T/m/"
	sed -i "$expr" "$T/m/$file"
	if cmp -s "$SRC/$file" "$T/m/$file"; then echo "o5cmdhost: mutant '$name' changed nothing"; missed=$((missed + 1)); continue; fi
	n=$((n + 1))
	if CC="cc -std=c99 -D_DEFAULT_SOURCE -O1 -w" build "$T/m" "$T/mb" > /dev/null 2>&1 && cases "$T/mb" 0; then
		echo "o5cmdhost: mutant not caught: $name"; missed=$((missed + 1))
	fi
done < "$HERE/mutants.txt"
[ "$missed" = 0 ] || { echo "o5cmdhost: FAILED ($missed mutants)"; exit 1; }
echo "o5cmdhost: $n mutations of the commands caught"
