#!/bin/bash
# О4.2 o4wm: the window server's slice in the emulator; the last scene's frame by hash (frame.sha256,
# "--update" after a look at it); then the same test against broken os/wm / kernel sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" [--update]
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; UPD=$8
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx $2 = frame png: exactly one "O4WM END 0 WRONG", no WRONG line, the kernel halts, no panic
	timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --frames 3000 --quiet --debug-fifo 8 --final-shot "$2" > "$O4/wm_out.txt" 2>&1 || true
	local o=$O4/wm_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4WM END' "$o")" = 1 ] \
		&& grep -qx 'O4WM END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O4/o4wm.mvx" "$O4/o4wm.png" || { grep -v ' ok$' "$O4/wm_out.txt"; echo "o4wm: FAILED"; exit 1; }
grep -c ' ok$' "$O4/wm_out.txt" | sed 's/^/o4wm: /; s/$/ checks ok/'
h=$(sha256sum < "$O4/o4wm.png" | cut -d' ' -f1)
if [ "$UPD" = --update ]; then echo "$h" > "$HERE/frame.sha256"; echo "o4wm: frame hash updated ($O4/o4wm.png)";
elif [ "$h" = "$(cat "$HERE/frame.sha256" 2>/dev/null)" ]; then echo "o4wm: the frame matches";
else echo "o4wm: FAILED: the frame differs ($O4/o4wm.png); look, then make o4wm UPDATE=--update"; exit 1; fi

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4wm: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4wm: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx" "$T/m.png"; then echo "o4wm: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "windows of an ended program stay"  wm/wm.c 's/if (wins\[i\].owner \&\& !__mv_alive(wins\[i\].owner)) drop(i);/(void)0;/'
mutant "no owner check"                    wm/wm.c 's/ || wins\[i\].owner != proc) return -1;/) return -1;/'
mutant "a new window not on top"           wm/wm.c '/^static int32_t do_open/,/^}/s/^\tz_top(i);/\tzorder[nz++] = (uint8_t)i;/'
mutant "8 shown windows allowed"           wm/wm.c 's/^\tif (show \&\& !bakeable_new(n) \&\& need_layer_count() >= LAYERS) return MV_EBUSY;/\tif (show \&\& !bakeable_new(n) \&\& need_layer_count() > LAYERS) return MV_EBUSY;/'
mutant "the surface not freed"             wm/wm.c 's/^\tif (w->surf) free_later(w->surf);/\t(void)0;/'
mutant "the shadow flag lost"              wm/wm.c 's/(w->flags \& MV_WIN_SHADOW ? WIN_SHADOW : 0)/0/'
mutant "move ignored"                      wm/wm.c 's/^\t\tw->x = q->a; w->y = q->b; push(i, MV_EV_MOVE/\t\tpush(i, MV_EV_MOVE/'
mutant "resize: the old surface kept"      wm/wm.c '/^static int32_t place/,/^}/s/^\t\tfree_later(os);/\t\t(void)os;/'
mutant "show 2 does not raise"             wm/wm.c 's/^\t\tif (q->a == 2) z_top(i);/\t\t(void)0;/'
mutant "hide ignored"                      wm/wm.c 's/^\t\tw->shown = q->a != 0;/\t\tw->shown = 1;/'
mutant "alpha ignored"                     wm/wm.c 's/^\t\tw->alpha = a;/\t\t(void)a;/'
mutant "a window's surface freed by its program" gfx/gfx.c 's/^\tif (s->proc != K_PUB->cur->process) return;/\t(void)0;/'
echo "o4wm: $n mutations of wm caught"
