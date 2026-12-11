#!/bin/bash
# Б2.1 b2load: the sound under load measured (tests/b2load/loadmain.c): a table; Б2.2: its bounds checked (the voice
# never empty, queued >= 200 ms, MIDI late <= 50 ms; at --mhz 52 = TG68K 25 MHz, B2_MHZ=N another), then the same against broken Play sources (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Play.mvx> <play rebuild>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
python3 "$HERE/mkfiles.py" "$T/snd" "$SDK/tests/o7mod/mkmod.py"
passes() {   # $1 = Play.mvx
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs ::Snd 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Play.mvx
	for a in view paint notepad calc monitor; do mcopy -i "$T/disk.img" "$O4/$a.mvx" ::Programs/; done   # the "apps" phase
	mcopy -i "$T/disk.img" "$T/snd/long.mod" "$T/snd/long.wav" "$T/snd/long.mid" "$T/snd/big.bin" "$T/snd/pic.jpg" ::Snd/
	(cd "$T" && timeout "${O4_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 16000 --mhz "${B2_MHZ:-52}" --quiet --debug-fifo 8 \
		--midi "$T/midi.txt" > "$O4/b2load_out.txt" 2>&1) || true
	local o=$O4/b2load_out.txt
	! grep -q '  WRONG$\|PANIC\|DEBUG FIFO' "$o" && grep -qx 'B2LOAD END 0 WRONG' "$o"
}
o=$O4/b2load_out.txt
if ! passes "$APP"; then grep '^B2 \|WRONG\|PANIC' "$o"; tail -5 "$o"; echo "b2load: FAILED"; exit 1; fi
grep '^B2 \|^B2CPU ' "$o" | sed 's/^B2 /b2load: /; s/^B2CPU /b2load: cpu: /'
grep -c ' ok$' "$o" | sed 's/^/b2load: /; s/$/ checks ok/'

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/play/play.c: Play.mvx rebuilt
	mut_gate "$SDK/apps/play/play.c" || return 0
	sed "$2" "$SDK/apps/play/play.c" > "$T/play.c"
	cmp -s "$SDK/apps/play/play.c" "$T/play.c" && { echo "b2load: mutation '$1' changed nothing"; exit 1; }
	$REBUILD PLAY_SRC="$T/play.c" PLAY_OUT="$T/m" > /dev/null 2>&1 || { echo "b2load: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b2load: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the feeder at MV_PRI_NORMAL"           's/4096, MV_PRI_AUDIO - 2, { 0 }, "Play feeder"/4096, MV_PRI_NORMAL, { 0 }, "Play feeder"/'
mutant "no feeder: the window fills"           's/		feeder = f > 0 ? f : 0;/		feeder = 0; if (f > 0) mv_task_kill(f);/'
echo "b2load: $n mutants caught"
