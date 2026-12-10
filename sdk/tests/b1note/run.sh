#!/bin/bash
# Б1.2 b1note: Notepad. 1) notecore.c (+ edcore.c's search) on the PC (notehost.c, ASan), then against broken sources of
# it (each must fail); 2) Notepad.mvx in the emulator (notemain.c): frames and notepad.cfg against ref/ (notecheck.py;
# B1NOTE_UPDATE=1 B1NOTE_NO_MUTANTS=1 make b1note: the references written, after a look), then broken note.c / ui.c.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Notepad.mvx> <note rebuild> <cross> "<kcflags>" "<ld + flags>" "<objects>" "<libraries>"
# <note rebuild>: builds Notepad.mvx from NOTE_SRC=<source> into NOTE_OUT=<path without .mvx> (make note-mut); the rest:
# the test .mvx linked again with a broken os/ui/ui.c (the file dialog's mutants)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
UPDATE=${B1NOTE_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
CORE=$SDK/apps/notepad/notecore.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

host() {   # $1 = notecore.c, $2 = edcore.c (default: the real one): the host checks all pass
	gcc -std=c99 -D_DEFAULT_SOURCE -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
		-iquote "$SDK/apps/notepad" -iquote "$SDK/apps/common" -iquote "$SDK/apps/mc" -o "$T/notehost" "$HERE/notehost.c" "$1" \
		"${2:-$SDK/apps/common/edcore.c}" 2> "$T/cc.txt" || return 2
	"$T/notehost" > "$T/host.txt" 2>&1
}
host "$CORE" || { cat "$T/cc.txt"; grep -v ' ok$' "$T/host.txt" | tail -30; echo "b1note: the core FAILED"; exit 1; }
tail -1 "$T/host.txt"

passes() {   # $1 = Notepad.mvx, $2 = the test .mvx (default: the real one)
	rm -f -- "$T"/*_000.png "$O4/note_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mmd -i "$T/disk.img" ::System/Settings 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Notepad.mvx
	mcopy -s -m -i "$T/disk.img" "$T/docs" ::Documents      # fixed times: the dialog's frames
	(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "${2:-$TEST}" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O4/note_out.txt" 2>&1) || true
	local o=$O4/note_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1NOTE END' "$o")" = 1 ] \
		&& grep -qx 'B1NOTE END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/notecheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/note_check.txt" 2>&1
}

mkdir -p "$HERE/ref"
mkdir -p "$T/docs/Папка"                 # /disk/Documents: the texts, long.txt (1000 lines), a folder; 10.12.2026 17:58
cp "$HERE"/docs/* "$T/docs/"
printf 'Malvina OS\r\nreadme\r\n' > "$T/docs/readme.txt"   # CR LF (git would make it LF)
for k in $(seq 1 1000); do printf '%04d the quick brown fox jumps over the lazy dog\n' "$k"; done > "$T/docs/long.txt"
touch -d "2026-12-10 17:58" "$T/docs"/* "$T/docs/Папка"
passes "$APP" || { grep -v ' ok$' "$O4/note_out.txt" | grep -v '^EMU \|^NOTE' | tail -30; cat "$O4/note_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/note_fail"; mkdir -p "$O4/note_fail"; cp "$T"/*.png "$O4/note_fail/" 2>/dev/null || true; echo "b1note: FAILED (frames: $O4/note_fail)"; exit 1; }
grep -c ' ok$' "$O4/note_out.txt" | sed 's/^/b1note: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9; do cp "$T/n${k}_000.png" "$O4/note_n$k.png"; done
echo "b1note: frames to look at: $O4/note_n1.png .. n9.png"
grep '^cost:' "$O4/note_out.txt" | sed 's/^/b1note: /'
sed 's/^notecheck/b1note/' "$O4/note_check.txt"

[ -n "$B1NOTE_NO_MUTANTS" ] && exit 0
n=0
emut() {   # $1 = what, $2 = sed script on edcore.c (Notepad's search): the host checks must fail
	local src=$SDK/apps/common/edcore.c
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/edcore.c"
	cmp -s "$src" "$T/edcore.c" && { echo "b1note: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$CORE" "$T/edcore.c" || r=$?
	[ $r = 2 ] && { echo "b1note: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1note: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
umut() {   # $1 = what, $2 = sed script on os/ui/ui.c: the test .mvx linked with it
	local src=$SDK/os/ui/ui.c
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/ui.c"
	cmp -s "$src" "$T/ui.c" && { echo "b1note: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$SDK/os/ui" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$T/ui.o" "$T/ui.c" || { echo "b1note: mutation '$1' does not build"; exit 1; }
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = ui.o ]; then objs="$objs $T/ui.o"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "b1note: mutation '$1': no ui.o in the test"; exit 1; }
	$LDCMD -o "$T/k.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/k.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
	if passes "$APP" "$T/k.mvx"; then echo "b1note: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
cmut() {   # $1 = what, $2 = sed script on notecore.c: the host checks must fail
	mut_gate "$CORE" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CORE" > "$T/notecore.c"
	cmp -s "$CORE" "$T/notecore.c" && { echo "b1note: mutation '$1' changed nothing"; exit 1; }
	local r=0
	host "$T/notecore.c" || r=$?
	[ $r = 2 ] && { echo "b1note: mutation '$1' does not build"; exit 1; }
	[ $r = 0 ] && { echo "b1note: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant() {   # $1 = what, $2 = sed script on note.c: Notepad.mvx rebuilt
	mut_gate "$SDK/apps/notepad/note.c" || return 0
	sed "$2" "$SDK/apps/notepad/note.c" > "$T/note.c"
	cmp -s "$SDK/apps/notepad/note.c" "$T/note.c" && { echo "b1note: mutation '$1' changed nothing"; exit 1; }
	$REBUILD NOTE_SRC="$T/note.c" NOTE_OUT="$T/m" > /dev/null 2>&1 || { echo "b1note: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "b1note: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
[ -f "$HERE/mutants.sh" ] && . "$HERE/mutants.sh"
echo "b1note: $n mutants caught"
