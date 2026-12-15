#!/bin/bash
# Н3.0 n30full: full screen windows (OS-API 80); the frames checked (fullcheck.py), then the same test against broken
# os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T/full_000.png" "$T/hint_000.png"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 3000 --quiet --debug-fifo 8 > "$O4/full_out.txt" 2>&1) || true
	local o=$O4/full_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N30FULL END' "$o")" = 1 ] \
		&& grep -qx 'N30FULL END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/fullcheck.py" "$T/full_000.png" "$T/hint_000.png" "$o" "$OS/wm/menu.h" > "$O4/full_frame.txt" 2>&1
}

passes "$O4/n30full.mvx" || { grep -v ' ok$' "$O4/full_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/full_frame.txt"; cp "$T/hint_000.png" "$O4/full_look.png" 2>/dev/null; echo "n30full: FAILED"; exit 1; }
grep -c ' ok$' "$O4/full_out.txt" | sed 's/^/n30full: /; s/$/ checks ok/'
cp "$T/hint_000.png" "$O4/full_look.png" && echo "n30full: a frame to look at: $O4/full_look.png"
sed 's/^fullcheck/n30full/' "$O4/full_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "n30full: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "n30full: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "n30full: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "F11 not the server's"                  wm/wm.c 's/if (k == 0x44 \&\& !up \&\& !mopen/if (0 \&\& k == 0x44 \&\& !up \&\& !mopen/'
mutant "F11 for a window without RESIZE"       wm/wm.c 's/((wins\[focus\].flags \& MV_WIN_FULLSCREEN ? wins\[focus\].fflags : wins\[focus\].flags) \& MV_WIN_RESIZE)/1/'
mutant "the frame kept"                        wm/wm.c 's/w->flags = (f0 \& ~(MV_WIN_DECOR | MV_WIN_SHADOW)) | MV_WIN_FULLSCREEN;/w->flags = f0 | MV_WIN_FULLSCREEN;/'
mutant "not raised"                            wm/wm.c 's/if (on \&\& w->shown) { z_top(i); if/if (on \&\& w->shown) { if/'
mutant "not focused"                           wm/wm.c 's/if (!(w->flags \& MV_WIN_NOFOCUS)) set_focus(i); hint_show(i); }/hint_show(i); }/'
mutant "back not where it was"                 wm/wm.c 's/oy = w->oy, x = w->fx, y = w->fy,/oy = w->oy, x = 0, y = 24,/'
mutant "another program's window: stays full"  wm/wm.c 's/^\t\tfull_set(old, 0);           \/\* Н3.0/\t\t(void)0;           \/* Н3.0/'
mutant "its own dialog: back to the window"     wm/wm.c 's/ \&\& wins\[i\].owner != wins\[old\].owner$//'
mutant "F10: the menu over the full one"        wm/wm.c 's/if ((wins\[focus\].flags \& MV_WIN_FULLSCREEN) \&\& full_set(focus, 0)) return 0;/(void)0;/'
mutant "F10 kept from the full one"             wm/wm.c 's/|| (wins\[focus\].fflags \& MV_WIN_RESIZE)))/|| 0))/'
mutant "a full one dragged"                    wm/wm.c 's/!(wins\[u\].flags \& (MV_WIN_NOFOCUS | MV_WIN_FULLSCREEN));/!(wins[u].flags \& MV_WIN_NOFOCUS);/'
mutant "the wheel at the volume: the volume's" wm/wm.c 's/x < VOL_X0 + 26 \&\& hit(x, y, \&z) < 0; }/x < VOL_X0 + 26; }/'
mutant "a dialog full"                         wm/wm.c 's/^\tif (w->flags \& MV_WIN_DIALOG) return MV_EINVAL;/\t(void)0;/'
mutant "moved while full: moved"               wm/wm.c 's/if (w->flags \& MV_WIN_FULLSCREEN) { w->fx = q->a;/if (0) { w->fx = q->a;/'
mutant "resized while full: resized"           wm/wm.c 's/if (w->flags \& MV_WIN_FULLSCREEN) { w->fw = q->a;/if (0) { w->fw = q->a;/'
mutant "opened full: a window"                 wm/wm.c 's/int full = (n->flags \& MV_WIN_FULLSCREEN) \&\&/int full = 0 \&\&/'
mutant "no hint"                               wm/wm.c 's/if (!(wins\[i\].fflags \& MV_WIN_RESIZE) || mopen || sw_on) return;/return;/'
mutant "the hint stays"                        wm/wm.c 's/if (mv_time_us() >= hint_due \&\& !mopen) layer0_off();/(void)0;/'
echo "n30full: $n mutations of full screen caught"
