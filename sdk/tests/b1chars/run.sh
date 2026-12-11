#!/bin/bash
# Б1.6 b1chars: the character map. 1) cnames.h as tools/mkcharnames.py makes it from fonts/; charcore.c on the PC
# (charhost.c, ASan: the system fonts' files), then against broken sources of it (each must fail); 2) CharMap.mvx in
# the emulator (charmain.c): frames and charmap.cfg against ref/ (charcheck.py; B1CHARS_UPDATE=1 B1CHARS_NO_MUTANTS=1
# make b1chars: the references written, after a look), the live checks (the keys, the clipboard, «Перейти»), then
# broken charmap.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <CharMap.mvx> <charmap rebuild>
# <charmap rebuild>: builds CharMap.mvx from CM_SRC=<source> into CM_OUT=<path without .mvx> (make charmap-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1CHARS_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
APPD=$SDK/apps/charmap
CORE=$APPD/charcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

python3 "$SDK/tools/mkcharnames.py" "$SDK/fonts" "$T/cnames.h" > /dev/null
cmp -s "$T/cnames.h" "$APPD/cnames.h" || { echo "b1chars: apps/charmap/cnames.h is not as tools/mkcharnames.py makes it"; exit 1; }
host() {   # $1 = charcore.c: the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$APPD" -o "$T/charhost" "$HERE/charhost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/charhost" "$SDK/fonts" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1chars: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = CharMap.mvx
	rm -f -- "$T"/*_000.png "$O4/chars_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/CharMap.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-240}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-11 18:01:00" --frames 12000 \
		--quiet --debug-fifo 8 > "$O4/chars_out.txt" 2>&1) || true
	local o=$O4/chars_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1CHARS END' "$o")" = 1 ] \
		&& grep -qx 'B1CHARS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/charcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/chars_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/chars_out.txt" | grep -v '^EMU \|^CHSHOT\|^CMCFG' | tail -30; cat "$O4/chars_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/chars_fail"; mkdir -p "$O4/chars_fail"; cp "$T"/*.png "$O4/chars_fail/" 2>/dev/null || true; echo "b1chars: FAILED (frames: $O4/chars_fail)"; exit 1; }
grep -c ' ok$' "$O4/chars_out.txt" | sed 's/^/b1chars: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6; do cp "$T/ch${k}_000.png" "$O4/chars_ch$k.png"; done
echo "b1chars: frames to look at: $O4/chars_ch1.png .. ch6.png"
grep '^cost:\|^mem:' "$O4/chars_out.txt" | sed 's/^/b1chars: /'
sed 's/^charcheck/b1chars/' "$O4/chars_check.txt"

[ -n "$B1CHARS_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on charcore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/charcore.c"
	cmp -s "$CORE" "$T/charcore.c" && { echo "b1chars: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/charcore.c" || r=$?
	[ $r = 2 ] && { echo "b1chars: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1chars: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on charmap.c: CharMap.mvx rebuilt
	mut_gate "$APPD/charmap.c" || return 0
	sed "$2" "$APPD/charmap.c" > "$T/charmap.c"
	cmp -s "$APPD/charmap.c" "$T/charmap.c" && { echo "b1chars: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CM_SRC="$T/charmap.c" CM_OUT="$T/m" > /dev/null 2>&1 || { echo "b1chars: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1chars: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1chars: $n mutants caught"
