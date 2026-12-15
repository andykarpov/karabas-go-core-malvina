#!/bin/bash
# Н3.4 n34own: OS-API 82, MV_UI_OWN (the program's own place in ui): the pixels read back on the 68000 (ownmain.c),
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "N34OWN END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$O4/font.img" "$T/font.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/n34own_out.txt" 2>&1) || true
	local o=$O4/n34own_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N34OWN END' "$o")" = 1 ] \
		&& grep -qx 'N34OWN END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O4/n34own.mvx" || { grep -v ' ok$' "$O4/n34own_out.txt" | grep -v '^EMU '; echo "n34own: FAILED"; exit 1; }
echo "n34own: $(grep -c ' ok$' "$O4/n34own_out.txt") checks ok"
cp "$T/o1_000.png" "$O4/n34own_o1.png" 2>/dev/null && echo "n34own: the frame to look at: $O4/n34own_o1.png"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "n34own: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "n34own: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "n34own: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "own: the window's place not kept"      ui/ui.c 's/mv_copy(w, x0, y0, u->s,/if (0) mv_copy(w, x0, y0, u->s,/'
mutant "own: a hidden one kept"                ui/ui.c 's/if (e->kind != MV_UI_OWN || !shown(u, e)) continue;/if (e->kind != MV_UI_OWN) continue;/'
mutant "own: drawn as the page by itself"      ui/ui.c 's/ || e->kind == MV_UI_OWN) return;   \/\* another tab/) return;   \/* another tab/'
mutant "own: refused by mv_ui_add"             ui/ui.c 's/it->kind > MV_UI_OWN) return MV_EINVAL;/it->kind > MV_UI_SLIDER) return MV_EINVAL;/'
echo "n34own: $n mutants caught"
