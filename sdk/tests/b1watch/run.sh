#!/bin/bash
# Б1.2 b1watch: mv_dir_watch (dos slot 40, correction 71) in the emulator (watchmain.c), then the same test against
# broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; DISK=$8
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
passes() {   # $1 = .mvx: exactly one "B1WATCH END 0 WRONG", the kernel halts, no panic
	cp "$DISK" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 3000 --quiet --debug-fifo 8 > "$O4/watch_out.txt" 2>&1) || true
	local o=$O4/watch_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^B1WATCH END' "$o")" = 1 ] \
		&& grep -qx 'B1WATCH END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
passes "$O4/b1watch.mvx" || { grep -v ' ok$' "$O4/watch_out.txt" | grep -v '^EMU ' | tail -30; echo "b1watch: FAILED"; exit 1; }
grep -c ' ok$' "$O4/watch_out.txt" | sed 's/^/b1watch: /; s/$/ checks ok/'
grep '^cost:' "$O4/watch_out.txt" | sed 's/^/b1watch: /'

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "b1watch: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base" || { echo "b1watch: mutation '$1' does not build"; exit 1; }
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "b1watch: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "b1watch: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
. "$HERE/mutants.sh"
echo "b1watch: $n mutants caught"
