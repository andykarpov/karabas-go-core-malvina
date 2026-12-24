#!/bin/bash
# О47 o47diag: the trouble on the screen (diagmain.c): the strip's first lines against ref/ (the others have addresses and
# times of this build in them); no strip when nothing is wrong, and none after a slow start.
#   run.sh <diag.mvx> <emulator> <loader.rom> <disk image> <out dir>        O47DIAG_UPDATE=1: ref/ written, after a look
set -e
MVX=$1; EMU=$2; ROM=$3; IMG=$4; O=$5
HERE=$(cd "$(dirname "$0")" && pwd); OS=$HERE/../../os
export MTOOLS_SKIP_CHECK=1
mkdir -p "$O"
one() {   # $1 = the case, $2 = the frame's name, $3 = frames
	cp "$IMG" "$O/disk.img"
	mmd -i "$O/disk.img" ::System 2>/dev/null || true
	mcopy -o -i "$O/disk.img" "$MVX" ::AUTORUN.MVX
	mcopy -o -i "$O/disk.img" "$OS/pics/Boot.mvp" ::System/Boot.mvp
	echo "$1" > "$O/case.txt"; mcopy -o -i "$O/disk.img" "$O/case.txt" ::case.txt
	timeout 120 "$EMU" --rom "$ROM" --disk "$O/disk.img" --frames "$3" --final-shot "$O/$2.png" --quiet --debug-fifo 8 > "$O/$2.txt" 2>&1 || true
}
one good good 1300
one slow slow 900
one slow after 1700
one long long 900
one panic panic 1000
one crash crash 1000
grep -q '^KERNEL PANIC: a task.s context in supervisor mode (vector 100)' "$O/panic.txt" || { tail "$O/panic.txt"; echo "o47diag: FAILED: no panic"; exit 1; }
grep -q "^CRASH task .* 'a system task': illegal" "$O/crash.txt" || { tail "$O/crash.txt"; echo "o47diag: FAILED: no crash"; exit 1; }
python3 "$HERE/diagcheck.py" "$O" "$HERE/ref" ${O47DIAG_UPDATE:+--update}
