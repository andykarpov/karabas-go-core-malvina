#!/bin/bash
# Б1.5 b1mon: the system monitor. 1) moncore.c on the PC (monhost.c, ASan), then against broken sources of it (each
# must fail); 2) Monitor.mvx in the emulator (monmain.c): frames from the tasks of a file, monitor.cfg against ref/
# (moncheck.py; B1MON_UPDATE=1 B1MON_NO_MUTANTS=1 make b1mon: the references written, after a look), the live checks
# (a spinning task, stopping a process), then broken monitor.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Monitor.mvx> <monitor rebuild> <Paint stub> <Clock stub>
# <monitor rebuild>: builds Monitor.mvx from MON_SRC=<source> into MON_OUT=<path without .mvx> (make monitor-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; PAINT=$6; CLOCK=$7
UPDATE=${B1MON_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
CORE=$SDK/apps/monitor/moncore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
FREE=14680064                       # 14 MiB free on /disk for m4 (a multiple of the cluster)

host() {   # $1 = moncore.c: the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/monitor" -o "$T/monhost" "$HERE/monhost.c" "$1" 2> "$T/cc.txt" || return 2
	timeout 20 "$T/monhost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1mon: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Monitor.mvx
	rm -f -- "$T"/*_000.png "$O4/mon_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Monitor.mvx
	mcopy -i "$T/disk.img" "$PAINT" ::Programs/Paint.mvx
	mcopy -i "$T/disk.img" "$CLOCK" ::Programs/Clock.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	# /disk filled up to FREE bytes free by a pad: m4 (the bar, "free ... of ...") no longer moves when a catalog grows
	local free cl pad
	free=$(mdir -i "$T/disk.img" :: | sed -n 's/^ *\([0-9 ]*\) bytes free.*/\1/p' | tr -d ' ')
	cl=$(( $(minfo -i "$T/disk.img" :: | sed -n 's/^cluster size: \([0-9]*\) sectors.*/\1/p') * 512 ))
	pad=$(( (free - FREE) / cl * cl ))
	[ "$pad" -ge 0 ] || { echo "b1mon: the image has $free bytes free, under $FREE: lower FREE in run.sh (and look at m4)"; return 1; }
	head -c "$pad" /dev/zero > "$T/pad.bin"; mcopy -i "$T/disk.img" "$T/pad.bin" ::System/pad.bin
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-11 18:01:00" --frames 9000 \
		--quiet --debug-fifo 8 > "$O4/mon_out.txt" 2>&1) || true
	local o=$O4/mon_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1MON END' "$o")" = 1 ] \
		&& grep -qx 'B1MON END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/moncheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/mon_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/mon_out.txt" | grep -v '^EMU \|^MON' | tail -30; cat "$O4/mon_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/mon_fail"; mkdir -p "$O4/mon_fail"; cp "$T"/*.png "$O4/mon_fail/" 2>/dev/null || true; echo "b1mon: FAILED (frames: $O4/mon_fail)"; exit 1; }
grep -c ' ok$' "$O4/mon_out.txt" | sed 's/^/b1mon: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7; do cp "$T/m${k}_000.png" "$O4/mon_m$k.png"; done
echo "b1mon: frames to look at: $O4/mon_m1.png .. m7.png"
grep '^cost:\|^live:' "$O4/mon_out.txt" | sed 's/^/b1mon: /'
sed 's/^moncheck/b1mon/' "$O4/mon_check.txt"

[ -n "$B1MON_NO_MUTANTS" ] && exit 0
n=0
cmut() {   # $1 = what, $2 = sed script on moncore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/moncore.c"
	cmp -s "$CORE" "$T/moncore.c" && { echo "b1mon: mutation '$1' changed nothing"; exit 1; }
	cp "$SDK/apps/monitor/moncore.h" "$T/"
	local r=0
	host "$T/moncore.c" || r=$?
	[ $r = 2 ] && { echo "b1mon: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1mon: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on monitor.c: Monitor.mvx rebuilt
	mut_gate "$SDK/apps/monitor/monitor.c" || return 0
	sed "$2" "$SDK/apps/monitor/monitor.c" > "$T/monitor.c"
	cmp -s "$SDK/apps/monitor/monitor.c" "$T/monitor.c" && { echo "b1mon: mutation '$1' changed nothing"; exit 1; }
	$REBUILD MON_SRC="$T/monitor.c" MON_OUT="$T/m" > /dev/null 2>&1 || { echo "b1mon: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1mon: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1mon: $n mutants caught"
