#!/bin/bash
# О25.4 o25app: Devices.mvx in the emulator (appmain.c, appcheck.py; O25APP_UPDATE=1 O4_NO_MUTANTS=1 make o25app: the
# references written, after a look), on an old core too; then broken sources of it (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Devices.mvx> <devices rebuild>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${O25APP_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

one() {   # $1 = "" or "--old-core", $2 = the output, the rest: the emulator's and (after --) the check's
	local old=$1 o=$2; shift 2
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" $old --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-20 18:01:00" --frames 4000 \
		--quiet --debug-fifo 8 --midi "$T/midi.txt" --midi-pc "$T/pc.txt" --matrix "$T/matrix.txt" > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$' "$o" && grep -qx 'O25APP END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/appcheck.py" "$o" "$T" "$HERE/ref" "$@" $UPDATE > "$o.chk" 2>&1
}
passes() {   # $1 = Devices.mvx
	rm -f -- "$T"/*_000.png "$T"/*.txt "$O4"/o25app_*.txt*
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Devices.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	one "" "$O4/o25app_out.txt" "$T/midi.txt" "$T/pc.txt" "$T/matrix.txt" && one --old-core "$O4/o25app_old.txt"
}
R=0; passes "$APP" || R=1
rm -rf -- "${O4:?}/o25app"; mkdir -p "$O4/o25app"; cp "$T"/*_000.png "$O4/o25app/" 2>/dev/null || true
[ $R = 0 ] || { cat "$O4"/o25app_out.txt "$O4"/o25app_old.txt 2>/dev/null | grep -v ' ok$\|^EMU ' | tail -30; cat "$O4"/o25app_*.chk 2>/dev/null || true; echo "o25app: FAILED (frames: $O4/o25app)"; exit 1; }
cat "$O4"/o25app_out.txt "$O4"/o25app_old.txt | grep -c ' ok$' | sed 's/^/o25app: /; s/$/ checks ok/'
grep -h '^cost:' "$O4/o25app_out.txt" | sed 's/^/o25app: /'
cat "$O4"/o25app_*.chk | sed 's/^appcheck/o25app/'

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/devices/devices.c
	mut_gate "$SDK/apps/devices/devices.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/apps/devices/devices.c" > "$T/devices.c"
	cmp -s "$SDK/apps/devices/devices.c" "$T/devices.c" && { echo "o25app: mutation '$1' changed nothing"; exit 1; }
	$REBUILD DEV_SRC="$T/devices.c" DEV_OUT="$T/m" > /dev/null 2>&1 || { echo "o25app: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "o25app: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "MIDI kept after its tab"        's/if (midi_on) mv_midi_read(0, 0, 0);/(void)0;/'
mutant "the matrix kept after its tab"  's/if (!busy) mv_matrix(0, 0); pen = 0;/pen = 0;/'
mutant "the port kept after its tab"    's/^		mv_close(ufd);$/		(void)0;/'
mutant "the notes left sounding"        's/^		hush();$/		(void)0;/'
mutant "not heard: still sent"          's/if (hear) { mv_midi_send/if (1) { mv_midi_send/'
mutant "busy: never tried again"        's/if (now < retry_us) return;/return;/'
mutant "a fast mouse leaves holes"      's/for (int k = 0; k <= n; k++) dot_at/for (int k = n; k <= n; k++) dot_at/'
mutant "the drawing does not stop a picture" 's/anim = -1; memset(led/memset(led/'
mutant "the chord has no end"           's/mv_time_us() + 700000 : 0;/0 : 0;/'
mutant "a log not at its end"           's/if (end) g->top = log_max(g);/(void)end;/'
mutant "an old core not said"           's/^	if (!have(page)) {$/	if (0) {/'
echo "o25app: $n mutants caught"
