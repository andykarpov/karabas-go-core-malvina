#!/bin/bash
# О4.5 o4drag: the cursor and dragging, frame by frame (dragcheck.py on the emulator's "GLIDE" lines),
# then the same test against broken os/wm / kernel sources (each must fail).
#   drag.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4DRAG END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$O4/ev.img" "$T/ev.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/ev.img" --frames 3000 --quiet --debug-fifo 8 > "$O4/drag_out.txt" 2>&1) || true
	local o=$O4/drag_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4DRAG END' "$o")" = 1 ] \
		&& grep -qx 'O4DRAG END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/dragcheck.py" "$o" > "$O4/drag_frames.txt" 2>&1
}

passes "$O4/o4drag.mvx" || { grep -v ' ok$' "$O4/drag_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/drag_frames.txt"; echo "o4drag: FAILED"; exit 1; }
grep -c ' ok$' "$O4/drag_out.txt" | sed 's/^/o4drag: /; s/$/ checks ok/'
cp "$T/look_000.png" "$O4/drag_look.png" && echo "o4drag: a frame to look at: $O4/drag_look.png"
grep '^cost:\|^load:' "$O4/drag_out.txt" | sed 's/^/o4drag: /'
sed 's/^dragcheck/o4drag/' "$O4/drag_frames.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4drag: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4drag: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4drag: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "VBL not taken"                      kernel/task.c 's/IRQ_INPUT | IRQ_VBL | IRQ_SND;/IRQ_INPUT | IRQ_SND;/'
mutant "the hot spot ignored"               kernel/drv.c 's/s->x = (int16_t)(px - k->hx);/s->x = px;/'
mutant "the dragged layer moved by wm"      wm/wm.c 's/uint32_t want = drag >= 0 \&\& dl >= 0 ?/uint32_t want = 0 \&\& dl >= 0 ?/'
mutant "the ring's pointer ignored"         wm/wm.c 's/cx = m->x; cy = m->y; /cx += m->dx; cy += m->dy; /'
mutant "a window's shape ignored"           wm/wm.c 's/t >= 0 ? wins\[t\].cursor : MV_CURSOR_ARROW;/MV_CURSOR_ARROW;/'
mutant "a window's own image ignored"       wm/wm.c 's/if (t >= 0 \&\& wins\[t\].cimg) {   \/\* a record/if (0) {   \/* a record/'
mutant "no MOVE shape while dragging"       wm/wm.c 's/drag >= 0 ? MV_CURSOR_MOVE :/drag >= 0 ? MV_CURSOR_ARROW :/'
mutant "mouse events while dragging"        wm/wm.c '/the left button anywhere in it/,/grab = -1;/s/^\t\t\t\t\thover = -1;$/\t\t\t\t\t(void)0;/'
mutant "no MV_EV_MOVE after a drag"         wm/wm.c 's/if (wins\[i\].x != drag_x0 || wins\[i\].y != drag_y0) {/if (0) {/'
mutant "no drag with Alt"                   wm/wm.c 's/if (mov \&\& (((mods \& MV_MOD_ALT) \&\& !(z \& Z_EDGE)) || z == Z_TITLE))/if (mov \&\& z == Z_TITLE)/'
mutant "the dragged window loses its layer" wm/wm.c 's/((zorder\[k\] == focus || zorder\[k\] == drag) \&\& seen <= LAYERS)/(zorder[k] == focus \&\& seen <= LAYERS)/'
mutant "the drag off before the frame wait" wm/wm.c 's/^\tif (!differ32(n, __mv_wm_hw, sizeof n)) { if (!same) in->drag = want; return; }/\tif (!same \&\& was) in->drag = 0;\n&/'
mutant "a 4th sprite"                       wm/wm.c '/^static int32_t serve_sprite/,/^}/s/^\t\treturn MV_EBUSY;/\t\treturn 1;/'
mutant "the sprites of the dead kept"       wm/wm.c 's/if (spr_owner\[k\] \&\& !__mv_alive(spr_owner\[k\])) {/if (0) {/'
mutant "the VBL handler past the blanking"   kernel/drv.c 's/^\tuint16_t l = VID_LINE; /\twhile (VID_LINE \& 0x8000) ; uint16_t l = VID_LINE; /'
echo "o4drag: $n mutations of the cursor / dragging caught"
