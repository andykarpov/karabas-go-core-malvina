#!/bin/bash
# О4.7 o4desk: the desktop (the top bar, the Dock, the field, minimise); the frame compared pixel by pixel (deskcheck.py), then the same test
# against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4DESK END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T/desk_000.png"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/desk_out.txt" 2>&1) || true
	local o=$O4/desk_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4DESK END' "$o")" = 1 ] \
		&& grep -qx 'O4DESK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/deskcheck.py" "$T/desk_000.png" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$HERE/../../fonts" > "$O4/desk_frame.txt" 2>&1
}

passes "$O4/o4desk.mvx" || { grep -v ' ok$' "$O4/desk_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/desk_frame.txt"; cp "$T/desk_000.png" "$O4/desk_look.png" 2>/dev/null; echo "o4desk: FAILED"; exit 1; }
grep -c ' ok$' "$O4/desk_out.txt" | sed 's/^/o4desk: /; s/$/ checks ok/'
cp "$T/desk_000.png" "$O4/desk_look.png" && echo "o4desk: a frame to look at: $O4/desk_look.png"
grep '^cost:\|^memory:' "$O4/desk_out.txt" | sed 's/^/o4desk: /'
sed 's/^deskcheck/o4desk/' "$O4/desk_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4desk: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4desk: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4desk: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the desktop not baked from base"       wm/wm.c 's/if (base) mv_copy(d, r.x0, r.y0, base, \&rr);/if (0) mv_copy(d, r.x0, r.y0, base, \&rr);/'
mutant "the field under the top bar"           wm/wm.c 's/fy0 = TOPH; fy1 = FIELD_Y1;/fy0 = 0; fy1 = FIELD_Y1;/'
mutant "the field over the Dock"                wm/wm.c 's/fy0 = TOPH; fy1 = FIELD_Y1;/fy0 = TOPH; fy1 = SH;/'
mutant "centred on the screen, not the field"   wm/wm.c 's/? fy0 + (fy1 - fy0 - w->h) \/ 2 : fy0)/? (SH - w->h) \/ 2 : fy0)/'
mutant "VBL: dragged below the field"           kernel/drv.c 's/if (y > hi) y = hi;/(void)0;/'
mutant "the bar's name kept after a focus"      wm/wm.c 's/^\tbar_dirty = 1;                  \/\* the top bar/\t(void)0; \/* the top bar/'
mutant "a click on the bar is the desktop's"    wm/wm.c 's/if (u < 0 \&\& desk_on \&\& (cy < TOPH ||/if (u < 0 \&\& desk_on \&\& (0 ||/'
mutant "minimise does nothing"                  wm/wm.c 's/else if (z == Z_MIN) minimise(i);/else (void)0;/'
mutant "restored without a layer"               wm/wm.c 's/^\tif (!bakeable(w) \&\& need_layer_count() >= LAYERS) return MV_EBUSY;/\t(void)0;/'
mutant "no dot under a program"                 wm/wm.c 's/mv_fill(base, \&(mv_rect_t){ (int16_t)(x + dock_p \/ 2 - 2), (int16_t)(y + 27), 4, 2 }, DESK_DOCK_DOT);/(void)0;/'
mutant "the minimised not kept to bring back"    wm/wm.c 's/minis\[nmini++\] = (uint8_t)i;/(void)0;/'
mutant "the minimised drawn in the Dock again"  wm/wm.c 's/int32_t n = napps + 1, room/int32_t n = napps + nmini + 1, room/'
mutant "the Dock's ground not restored"         wm/wm.c 's/^\tmv_copy(base, 0, DOCK_Y, strip,/\tif (0) mv_copy(base, 0, DOCK_Y, strip,/'
mutant "the desktop's memory kept"              wm/wm.c 's/free_later(base); free_later(strip); free_later(icons);/(void)0;/'
mutant "the clock not the time"                 wm/wm.c 's/int32_t m = (int32_t)((t \/ 60) % (24 \* 60));/int32_t m = 0;/'
echo "o4desk: $n mutations of the desktop caught"
