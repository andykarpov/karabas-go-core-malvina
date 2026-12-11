#!/bin/bash
# О6.4 o6long: many programs at once (tests/o6long/longmain.c): 10 Clock copies pinned (dock.cfg), 16 running; the Dock's
# rows compared pixel by pixel (longcheck.py); the submenu and Alt+Tab frames to look at; then broken wm sources.
#   run.sh <build dir> <emulator> <kernel test .mvx> <o6apps image> <clock.mvx> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; IMG=$4; CLOCK=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$IMG" "$T/base.img"
for k in $(seq 6 40); do   # 6: the o6apps image has its Clock6 in Games (Б1.9)
 mcopy -o -i "$T/base.img" "$CLOCK" "::Programs/Clock$k.mvx"; done
{ echo '# the programs pinned in the Dock, in order (wm writes it)'; for k in $(seq 17 26); do echo "pin = /disk/Programs/Clock$k.mvx"; done; } > "$T/dock.cfg"
mmd -i "$T/base.img" ::System/Settings 2>/dev/null || true
mcopy -o -i "$T/base.img" "$T/dock.cfg" ::System/Settings/dock.cfg

passes() {   # $1 = .mvx: exactly one "O6LONG END 0 WRONG", the kernel halts, no panic; the Dock right
	cp "$T/base.img" "$T/disk.img"
	rm -f -- "$T"/l[123]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 9000 --quiet --debug-fifo 8 > "$O4/long_out.txt" 2>&1) || true
	local o=$O4/long_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O6LONG END' "$o")" = 1 ] \
		&& grep -qx 'O6LONG END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/longcheck.py" "$T" "$o" "$OS/wm/desk.h" "$HERE/../../fonts" "$CLOCK" > "$O4/long_frame.txt" 2>&1
}

passes "$TEST" || { grep -v ' ok$' "$O4/long_out.txt" | grep -v '^EMU '; cat "$O4/long_frame.txt"; for k in 1 2 3; do cp "$T/l${k}_000.png" "$O4/long_l$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6long: FAILED"; exit 1; }
grep -c ' ok$' "$O4/long_out.txt" | sed 's/^/o6long: /; s/$/ checks ok/'
for k in 1 2 3; do cp "$T/l${k}_000.png" "$O4/long_l$k.png"; done
echo "o6long: frames to look at: $O4/long_l1.png (the Dock), long_l2.png (the Programs submenu), long_l3.png (Alt+Tab)"
sed 's/^longcheck/o6long/' "$O4/long_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6long: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6long: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$OS/../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6long: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "over 24: still 32 a step"           wm/wm.c 's/dock_p = n > room \/ ITEM ? 24 : ITEM;/dock_p = ITEM;/'
mutant "the small icons: the 24's rows"     wm/wm.c 's/(int16_t)(ic == 24 ? 48 : 72), (int16_t)ic/48, (int16_t)ic/'
mutant "a pin's 16: its 24"                 wm/wm.c 's/(int16_t)(ic == 24 ? 0 : 24), (int16_t)ic, (int16_t)ic });   \/\* a pin/0, (int16_t)ic, (int16_t)ic });   \/* a pin/'
mutant "16 by 3 x 3: the first pixel only"  wm/wm.c 's/static void third16(const uint8_t \*ic, uint8_t \*h) { shrink(ic, h, 3); }/static void third16(const uint8_t *ic, uint8_t *h) { for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { h[(y * 16 + x) * 2] = ic[(3 * y * 48 + 3 * x) * 2]; h[(y * 16 + x) * 2 + 1] = ic[(3 * y * 48 + 3 * x) * 2 + 1]; } }/'
mutant "Б2.3: the Dock not read again (its key kept)"  wm/wm.c 's/^\t\tif (key\[i\] != v) { key\[i\] = v; same = 0; }/\t\t(void)v;/'
mutant "the dot as on a step 32"            wm/wm.c 's/(int16_t)(x + dock_p \/ 2 - 2), (int16_t)(y + 27)/(int16_t)(x + 14), (int16_t)(y + 27)/'
mutant "the trash 24 in a small Dock"       wm/wm.c 's/icon_at(ic == 24 ? IC_TRASH : IC_TRASH16, ic, x + off, y + top);/icon_at(IC_TRASH, 24, x + 4, y + 3);/'
echo "o6long: $n mutations of the full Dock caught"
