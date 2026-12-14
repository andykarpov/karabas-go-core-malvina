#!/bin/bash
# Н3.2 n32audius: the Audius client's core (apps/audius/aucore.c, aujson.c) on the PC (auhost.c, ASan + UBSan) against
# made-up answers (mkjson.py: the records its model expects; no captured data), each parsed whole, in 1-byte pieces,
# at two-piece splits and in random pieces; the requests, the hosts, the sources, the cache, the numbers. The core also
# built for the 68000 (-Werror). Then broken sources of it (mutants.sh: each must fail). Seconds.
#   run.sh <cross gcc> "<the OS's cflags>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
XCC=$1; XCFLAGS=$2
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HERE/../../apps/audius
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir -p "$T/d"
python3 "$HERE/mkjson.py" "$T/d"
for f in aucore aujson; do $XCC $XCFLAGS -Werror -iquote "$A" -c -o "$T/$f.o" "$A/$f.c"; done

host() {   # $1 = aucore.c, $2 = aujson.c: all checks pass, the dumps the model's
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$A" -o "$T/auhost" "$HERE/auhost.c" "$1" "$2" 2> "$T/cc.txt" || return 2
	timeout 60 "$T/auhost" "$T/d" > "$T/out.txt" 2> "$T/err.txt" || return 1
	grep -qx 'N32AUDIUS END 0 WRONG' "$T/out.txt" && diff -q <(grep -v '^N32AUDIUS END' "$T/out.txt") "$T/d/expect.txt" > /dev/null
}
host "$A/aucore.c" "$A/aujson.c" || {
	cat "$T/cc.txt"; tail -30 "$T/err.txt"; diff <(grep -v '^N32AUDIUS END' "$T/out.txt") "$T/d/expect.txt" | head -20
	echo "n32audius: FAILED"; exit 1; }
echo "n32audius: $(grep -c '^T ' "$T/out.txt") tracks, $(grep -c '^S ' "$T/out.txt") streams as the model's in every cut; $(tail -1 "$T/err.txt" | sed 's/^n32audius: //'); the 68000 build ok"

[ -n "$N32_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = aucore.c | aujson.c, $3 = sed script on it: the host checks must fail
	local src=$A/$2
	mut_gate "$src" || return 0
	cp "$A/aucore.c" "$A/aujson.c" "$T/"
	sed "$3" "$src" > "$T/$2"
	cmp -s "$src" "$T/$2" && { echo "n32audius: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/aucore.c" "$T/aujson.c" || r=$?
	[ $r = 2 ] && { cat "$T/cc.txt"; echo "n32audius: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "n32audius: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "n32audius: $n mutants caught"
