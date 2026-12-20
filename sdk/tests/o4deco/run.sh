#!/bin/bash
# О4.7 o4deco: frames and title bars; the frame compared pixel by pixel (decocheck.py), then the same test
# against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4DECO END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T/deco_000.png" "$O4/deco_frame.txt"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/deco_out.txt" 2>&1) || true
	local o=$O4/deco_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4DECO END' "$o")" = 1 ] \
		&& grep -qx 'O4DECO END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/decocheck.py" "$T/deco_000.png" "$o" "$OS/wm/frame.h" "$HERE/../../fonts" > "$O4/deco_frame.txt" 2>&1
}

passes "$O4/o4deco.mvx" || { grep -v ' ok$' "$O4/deco_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/deco_frame.txt"; cp "$T/deco_000.png" "$O4/deco_look.png" 2>/dev/null; echo "o4deco: FAILED"; exit 1; }
grep -c ' ok$' "$O4/deco_out.txt" | sed 's/^/o4deco: /; s/$/ checks ok/'
cp "$T/deco_000.png" "$O4/deco_look.png" && echo "o4deco: a frame to look at: $O4/deco_look.png"
grep '^cost:\|^memory:' "$O4/deco_out.txt" | sed 's/^/o4deco: /'
sed 's/^decocheck/o4deco/' "$O4/deco_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4deco: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4deco: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4deco: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the content a row higher"               wm/wm.c 's/w->oy = fl \& MV_WIN_DECOR ? 1 + DECO_TB : 0;/w->oy = fl \& MV_WIN_DECOR ? DECO_TB : 0;/'
mutant "the view not at the content"            gfx/gfx.c 's/v->vram = s->vram + (uint32_t)y \* s->stride/v->vram = s->vram + (uint32_t)(y - 1) * s->stride/'
mutant "the view's record never freed"          wm/wm.c 's/if (w->view \&\& w->view != w->surf) free_later(w->view);/(void)0;/'
mutant "the old focus' bar not repainted"       wm/wm.c 's/if (old >= 0 \&\& wins\[old\].owner) deco_paint(old);/(void)0;/'
mutant "a hidden window's bar not repainted"    wm/wm.c 's/^\tdeco_paint(i);                  \/\* hidden/\t(void)0; \/* hidden/'
mutant "VBL: the title dragged above the screen" kernel/drv.c 's/if (y < lo) y = lo;/(void)0;/'
mutant "wm: the title dragged above the screen" wm/wm.c 's/drag_lo = title ? fy0 : -32768;/drag_lo = -32768;/'
mutant "a button done released off it"          wm/wm.c 's/if (alive_win(i) \&\& hit(cx, cy, \&z) == i \&\& z == z0) deco_action(i, z);/if (alive_win(i)) deco_action(i, z0);/'
mutant "the resize zone outside as before (3)"  wm/wm.c 's/^#define EDGE_OUT 6/#define EDGE_OUT 3/'
mutant "RESIZE while resizing"                  wm/wm.c 's/^\t\t\t\t\trsz = u; rsz_e = z \& 15; rsz_px = cx; rsz_py = cy;/\t\t\t\t\trsz = u; rsz_e = z \& 15; rsz_px = cx; rsz_py = cy; push(u, MV_EV_RESIZE, 0, 0);/'
mutant "no least size"                          wm/wm.c 's/if (ch < mh) {/if (0) {/'
mutant "the corners' shapes swapped"           wm/wm.c 's/? MV_CURSOR_SIZE_D1 : MV_CURSOR_SIZE_D2;/? MV_CURSOR_SIZE_D2 : MV_CURSOR_SIZE_D1;/'
mutant "a resize kept after its window died"    wm/wm.c 's/^\tif (rsz == i) rsz = -1;/\t(void)0;/'
mutant "the button lit on the close: not red"   wm/wm.c 's/hot ? (k == 2 ? DECO_CLOSE_HOVER : DECO_HOVER)/hot ? DECO_HOVER/'
mutant "the title not cut"                      wm/wm.c 's/int32_t n = mv_text_fit(tfont, w->title, -1, bx - 18);/int32_t n = -1;/'
mutant "no title retried"                       wm/wm.c 's/^\t\ttext_later();/\t\t(void)0;/'
mutant "the frame's press to the program"       wm/wm.c 's/grab = z == Z_CONTENT ? u : -1;   \/\* the frame/grab = u;   \/* the frame/'
mutant "maximise does nothing"                  wm/wm.c 's/^\telse if (z == Z_MAX) maximise(i);/\telse if (0) maximise(i);/'
mutant "no way back from maximised"             wm/wm.c 's/^\tif (w->maxed) {$/\tif (0) {/'
mutant "no double click"                        wm/wm.c 's/dc_win == u \&\& in_ms - dc_ms < DCLICK_MS/0/'
mutant "the field's bottom not kept"            wm/wm.c 's/int32_t hi = fy1 - wins\[u\].h > fy0 ? fy1 - wins\[u\].h : fy0;/int32_t hi = 4095;/'
mutant "MV_WIN_DECOR on any format"             wm/wm.c 's/if ((n->flags \& MV_WIN_DECOR) \&\& n->format != MV_FMT_RGB565) return MV_EINVAL;/(void)0;/'
mutant "a dialog: three buttons"                wm/wm.c 's/return w->flags \& MV_WIN_DIALOG ? 1 : can_max/return can_max/'
mutant "a window of one size: three buttons"    wm/wm.c 's/MV_WIN_DIALOG ? 1 : can_max(w) ? 3 : 2;/MV_WIN_DIALOG ? 1 : 3;/'
mutant "its minimise takes for maximise"        wm/wm.c 's/place == 1 \&\& can_max(w) ? 1 : 0;/place == 1 ? 1 : 0;/'
mutant "the zones from the left"                wm/wm.c 's/button_at(w, nbuttons(w) - 1 - (int)((x - bx)/button_at(w, (int)((x - bx)/'
mutant "a dialog maximised"                      wm/wm.c 's/return (w->flags \& MV_WIN_RESIZE) \&\& !(w->flags \& MV_WIN_DIALOG);/return (w->flags \& MV_WIN_RESIZE) != 0;/'
echo "o4deco: $n mutations of the frames caught"
