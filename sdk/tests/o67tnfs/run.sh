#!/bin/bash
# О67 o67tnfs: tnfscore.c on the PC against tnfssrv.py (core.sh), then TNFS.mvx in the emulator (tnfsmain.c) against the same server;
# the ZiFi32 alone. Frames against ref/ (o65news/newscheck.py's way; O67_UPDATE=1 make o67tnfs: written, after a look).
#   run.sh <build dir> <emulator> "<tnfs rebuild>" <fonts image> <SD2 image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1 EMU=$2 REBUILD=$3 FONTS=$4 SD2=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
CORE=$SDK/apps/tnfs/tnfscore.c PROG=$SDK/apps/tnfs/tnfs.c
UPDATE=${O67_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1 TZ=UTC
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
echo "o67tnfs: core: $("$HERE/core.sh" "$CORE")" || exit 1
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::System/Settings 2>/dev/null || true
mcopy -o -i "$T/base.img" "$SDK/apps/tnfs/ru.cat" ::System/Locale/ru/tnfs.cat
mcopy -o -i "$T/base.img" "$O4/notepad.mvx" ::Programs/Notepad.mvx
passes() {   # $1 = TNFS.mvx, $2 = mode
	local m=$2 o=$O4/o67_out_$2.txt net="--esp-net simnet"
	rm -f -- "$T"/*_000.png "$O4/o67_check_$m.txt" "$T/port" "$T/got" "$T/cfg"
	python3 -u "$HERE/tnfssrv.py" ok "$O4/o67_srv.log" 16384 > "$T/port" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/port" ] && break; sleep 0.05; done
	[ -s "$T/port" ] || { echo "o67tnfs: UDP 127.0.0.1:16384 is taken"; exit 1; }
	cp "$T/base.img" "$T/disk.img"
	cp "$SD2" "$T/sd2.img"
	mmd -i "$T/sd2.img@@1M" ::malvina ::malvina/Settings 2>/dev/null || true
	printf 'server 127.0.0.1 Заглушка\nserver tnfs.example.org Другой\nlast 127.0.0.1\n' > "$T/cfg0"
	mcopy -o -i "$T/sd2.img@@1M" "$T/cfg0" ::malvina/Settings/tnfs.cfg
	echo "$m" > "$T/mode.txt"
	mcopy -o -i "$T/disk.img" "$T/mode.txt" ::
	mcopy -o -i "$T/disk.img" "$1" ::Programs/TNFS.mvx
	[ $m != zifi ] || net="--zifi --zifi-state 1 --esp-faults 2"          # no ESP8266
	(cd "$T" && timeout "${O67_TIMEOUT:-300}" "$EMU" --load "$O4/o67tnfs.mvx" --disk "$T/disk.img" --sd2 "$T/sd2.img" --frames 60000 --quiet --debug-fifo 8 \
		--rtc "2026-12-27 20:00:00" $net > "$o" 2>&1) || true
	kill "$SRV"; wait "$SRV" 2>/dev/null || true
	SRV=
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx "O67TNFS $m END 0 WRONG" "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	if [ $m = ok ]; then
		mcopy -n -i "$T/sd2.img@@1M" ::malvina/TNFS/127.0.0.1/games/c/C.D.U.tap "$T/got" && mcopy -n -i "$T/sd2.img@@1M" ::malvina/Settings/tnfs.cfg "$T/cfg" || return 1
		python3 -c "import random, sys; sys.exit(open('$T/got', 'rb').read() != random.Random(1).randbytes(43000))" || return 1
		printf 'server 127.0.0.1 Заглушка\nserver tnfs.example.org Другой\nserver 127.0.0.2 empty\nlast 127.0.0.1\n' | cmp - "$T/cfg" || return 1
		grep -q '^01 ' "$O4/o67_srv.log" || return 1            # it said goodbye
	fi
	grep -v '^O67SHOT x' "$o" | sed 's/^O67SHOT/O65SHOT/' > "$T/shots.txt"
	python3 "$HERE/../o65news/newscheck.py" "$T/shots.txt" "$T" "$HERE/ref" $UPDATE > "$O4/o67_check_$m.txt" 2>&1
}
for m in ok zifi; do
	s=$SECONDS
	passes "$O4/tnfs.mvx" $m && r=0 || r=1
	rm -rf -- "${O4:?}/o67_shots_$m"; mkdir -p "$O4/o67_shots_$m"; cp "$T"/*_000.png "$O4/o67_shots_$m/" 2>/dev/null || true
	[ $r = 0 ] || { grep -v ' ok$' "$O4/o67_out_$m.txt" | grep -v '^EMU ' | tail -30; cat "$O4/o67_check_$m.txt" 2>/dev/null || true
		echo "o67tnfs: FAILED ($m; frames: $O4/o67_shots_$m)"; exit 1; }
	echo "o67tnfs: $m: $(grep -c ' ok$' "$O4/o67_out_$m.txt") checks ok ($((SECONDS - s)) s); $(sed 's/^newscheck: //' "$O4/o67_check_$m.txt")"
done

n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o67tnfs: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() {
	mut_gate "$CORE" || return 0
	broken "$1" "$2" "$CORE"
	CORE_W=-w "$HERE/core.sh" "$T/m.c" > "$T/m.txt" 2>&1 && { echo "o67tnfs: mutation '$1' NOT caught"; exit 1; }
	grep -q 'FAILED' "$T/m.txt" || { cat "$T/m.txt"; echo "o67tnfs: mutation '$1' does not build"; exit 1; }
	return 0
}
mutant() {   # of tnfs.c, in the emulator
	mut_gate "$PROG" || return 0
	broken "$1" "$2" "$PROG"
	$REBUILD TNFS_SRC="$T/m.c" TNFS_OUT="$T/m" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o67tnfs: mutation '$1' does not build"; exit 1; }
	UPDATE= MALVINA_EMU_STOP_WRONG=1 O67_TIMEOUT=90 passes "$T/m.mvx" ok && { echo "o67tnfs: mutation '$1' NOT caught"; exit 1; }
	return 0
}
. "$HERE/mutants.sh"
[ $n = 0 ] || echo "o67tnfs: $n mutations caught"
