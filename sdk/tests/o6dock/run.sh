#!/bin/bash
# О6.1 o6dock: the programs pinned in the Dock (dock.cfg), a program's menu; three frames compared pixel by pixel (dockcheck.py),
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; IMG=$8
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/progs"
MTOOLS_SKIP_CHECK=1 mcopy -i "$IMG" ::Programs/Paint.mvx ::Programs/Clock.mvx "$T/progs/"

passes() {   # $1 = .mvx: exactly one "O6DOCK END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$IMG" "$T/disk.img"
	rm -f -- "$T"/d[123]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/dock_out.txt" 2>&1) || true
	local o=$O4/dock_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O6DOCK END' "$o")" = 1 ] \
		&& grep -qx 'O6DOCK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/dockcheck.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/menu.h" "$HERE/../../fonts" "$T/progs" > "$O4/dock_frame.txt" 2>&1
}

passes "$O4/o6dock.mvx" || { grep -v ' ok$' "$O4/dock_out.txt" | grep -v '^EMU \|^MENUITEM '; cat "$O4/dock_frame.txt"; for k in 1 2 3; do cp "$T/d${k}_000.png" "$O4/dock_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6dock: FAILED"; exit 1; }
grep -c ' ok$' "$O4/dock_out.txt" | sed 's/^/o6dock: /; s/$/ checks ok/'
for k in 1 2 3; do cp "$T/d${k}_000.png" "$O4/dock_look$k.png"; done; echo "o6dock: frames to look at: $O4/dock_look1.png .. 3"
grep '^cost:' "$O4/dock_out.txt" | sed 's/^/o6dock: /'
sed 's/^dockcheck/o6dock/' "$O4/dock_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6dock: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6dock: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6dock: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "dock.cfg not read"                  wm/wm.c 's/^\t\tpins_load();                    \/\* О6.1: dock.cfg \*\//\t\t(void)0;/'
mutant "the same path pinned twice"         wm/wm.c 's/npins < PIN_MAX \&\& pin_find(v) < 0) {/npins < PIN_MAX) {/'
mutant "the letters' case matters"          wm/wm.c 's/char x = \*a >= .a. \&\& \*a <= .z. ? (char)(\*a - 32) : \*a, y = \*b >= .a. \&\& \*b <= .z. ? (char)(\*b - 32) : \*b;/char x = *a, y = *b;/'
mutant "a missing file shown"               wm/wm.c 's/if (pins\[i\].present) { n\[m\].proc = 0;/if (1) { n[m].proc = 0;/'
mutant "a pin not running with a dot"       wm/wm.c 's/if (apps\[k\].proc) mv_fill(base, \&(mv_rect_t){ (int16_t)(x + dock_p/if (1) mv_fill(base, \&(mv_rect_t){ (int16_t)(x + dock_p/'
mutant "a pin's icon not from its file"     wm/wm.c 's/else if (!apps\[k\].proc \&\& pins\[apps\[k\].pin\].ic)/else if (0)/'
mutant "a second start while it starts"     wm/wm.c 's/if (k \&\& (sys_run_tid\[k - 1\] < 0 ||/if (0 \&\& (sys_run_tid[k - 1] < 0 ||/'
mutant "a running pin not in its cell"      wm/wm.c 's/if (q >= 0 \&\& j < pinned) { n\[j\].proc = p;/if (0) { n[j].proc = p;/'
mutant "the right button ignored"           wm/wm.c 's/else if (b == 1 \&\& dock_at(cx, cy) < 100)/else if (0)/'
mutant "the menu over the Dock"             wm/wm.c 's/if (up) y = mpy - h; /(void)0; /'
mutant "the missing pin dropped when written" wm/wm.c 's/for (int i = 0; i < npins \&\& r >= 0; i++) {/for (int i = 0; i < npins \&\& r >= 0; i++) if (pins[i].present) {/'
mutant "close all not sent"                 wm/wm.c 's/(wins\[i\].shown || wins\[i\].mini)) push(i, MV_EV_CLOSE, 0, 0);/0) push(i, MV_EV_CLOSE, 0, 0);/'
mutant "the process's path not known"       exec/proc.c 's/r = s\[k\] ? MV_EINVAL : (int32_t)k;/r = MV_EINVAL;/'
echo "o6dock: $n mutations of the Dock's pins caught"
