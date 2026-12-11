#!/bin/bash
# Б1.3 b1clock: the Clock. 1) clockcore.c on the PC (clockhost.c, ASan), then against broken sources of it (each must
# fail); 2) Clock.mvx in the emulator (clockmain.c; the clock from --rtc: the frames do not depend on the PC's time):
# frames and clock.cfg against ref/ (clockcheck.py; B1CLOCK_UPDATE=1 B1CLOCK_NO_MUTANTS=1 make b1clock: the references
# written, after a look), then broken clock.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Clock.mvx> <clock rebuild>
# <clock rebuild>: builds Clock.mvx from CLOCK_SRC=<source> into CLOCK_OUT=<path without .mvx> (make clock-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${B1CLOCK_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
CORE=$SDK/apps/clock/clockcore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = clockcore.c: the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/clock" -o "$T/clockhost" "$HERE/clockhost.c" "$1" 2> "$T/cc.txt" || return 2
	"$T/clockhost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1clock: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

python3 "$SDK/tools/mksounds.py" "$T/snd"
passes() {   # $1 = Clock.mvx
	rm -f -- "$T"/*_000.png "$O4/clock_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Sounds 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Clock.mvx
	mcopy -o -i "$T/disk.img" "$T/snd/timer-bell.wav" "$T/snd/timer-chime.wav" "$T/snd/timer-gong.wav" ::System/Sounds/
	printf 'lang = ru\ntz = +03:00\n' > "$T/locale.cfg"
	mcopy -o -i "$T/disk.img" "$T/locale.cfg" ::System/Settings/locale.cfg
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-10 10:09:30" --frames 9000 \
		--quiet --debug-fifo 8 --wav "$T/out.wav" > "$O4/clock_out.txt" 2>&1) || true
	local o=$O4/clock_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1CLOCK END' "$o")" = 1 ] \
		&& grep -qx 'B1CLOCK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/clockcheck.py" "$o" "$T" "$HERE/ref" "$T/out.wav" $UPDATE > "$O4/clock_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/clock_out.txt" | grep -v '^EMU \|^CLOCK' | tail -30; cat "$O4/clock_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/clock_fail"; mkdir -p "$O4/clock_fail"; cp "$T"/*.png "$O4/clock_fail/" 2>/dev/null || true; echo "b1clock: FAILED (frames: $O4/clock_fail)"; exit 1; }
grep -c ' ok$' "$O4/clock_out.txt" | sed 's/^/b1clock: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9 10 11 12 13; do cp "$T/k${k}_000.png" "$O4/clock_k$k.png"; done
echo "b1clock: frames to look at: $O4/clock_k1.png .. k13.png"
grep '^cost:' "$O4/clock_out.txt" | sed 's/^/b1clock: /'
sed 's/^clockcheck/b1clock/' "$O4/clock_check.txt"

[ -n "$B1CLOCK_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on clockcore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/clockcore.c"
	cmp -s "$CORE" "$T/clockcore.c" && { echo "b1clock: mutation '$1' changed nothing"; exit 1; }
	cp "$SDK/apps/clock/clocksin.h" "$T/"
	local r=0
	host "$T/clockcore.c" || r=$?
	[ $r = 2 ] && { echo "b1clock: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1clock: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on clock.c: Clock.mvx rebuilt
	mut_gate "$SDK/apps/clock/clock.c" || return 0
	sed "$2" "$SDK/apps/clock/clock.c" > "$T/clock.c"
	cmp -s "$SDK/apps/clock/clock.c" "$T/clock.c" && { echo "b1clock: mutation '$1' changed nothing"; exit 1; }
	$REBUILD CLOCK_SRC="$T/clock.c" CLOCK_OUT="$T/m" > /dev/null 2>&1 || { echo "b1clock: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1clock: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1clock: $n mutants caught"
