#!/bin/bash
# О6.1 o6menu: menus with icons, longer than the screen (OS-API 61); three frames compared pixel by pixel (menucheck6.py), then the same
# test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O6MENU END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/s[123]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/menu6_out.txt" 2>&1) || true
	local o=$O4/menu6_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O6MENU END' "$o")" = 1 ] \
		&& grep -qx 'O6MENU END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/menucheck6.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$OS/wm/menu.h" "$HERE/../../fonts" > "$O4/menu6_frame.txt" 2>&1
}

passes "$O4/o6menu.mvx" || { grep -v ' ok$' "$O4/menu6_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/menu6_frame.txt"; for k in 1 2 3; do cp "$T/s${k}_000.png" "$O4/menu6_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6menu: FAILED"; exit 1; }
grep -c ' ok$' "$O4/menu6_out.txt" | sed 's/^/o6menu: /; s/$/ checks ok/'
for k in 1 2 3; do cp "$T/s${k}_000.png" "$O4/menu6_look$k.png"; done; echo "o6menu: frames to look at: $O4/menu6_look1.png .. 3"
grep '^cost:\|^memory:' "$O4/menu6_out.txt" | sed 's/^/o6menu: /'
sed 's/^menucheck6/o6menu/' "$O4/menu6_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6menu: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6menu: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6menu: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no icon drawn"                         wm/wm.c 's/^\tif (it->icon \&\& mm->isurf) mv_blend/\tif (0) mv_blend/'
mutant "the texts not moved for the icons"     wm/wm.c 's/int32_t y = row_top(r), tx = micon ? 32 : 28;/int32_t y = row_top(r), tx = 28;/'
mutant "the icons' surface not freed"          wm/wm.c 's/^\tif (m->isurf) free_later(m->isurf);/\t(void)0;/'
mutant "a menu taller than the screen"         wm/wm.c 's/if (h > room) { mscr = 1;/if (0) { mscr = 1;/'
mutant "the wheel the other way"               wm/wm.c 's/menu_scroll(-2 \* m->wheel)/menu_scroll(2 * m->wheel)/'
mutant "scrolled past the last row"            wm/wm.c 's/^\tif (t > max) t = max;/\t(void)0;/'
mutant "the arrows held: no scroll"            wm/wm.c 's/^\tmenu_tick();/\t(void)0;/'
mutant "the keys do not scroll"                wm/wm.c 's/^\t\tif (mon(r)) menu_see(r);/\t\tif (mon(r)) menu_lit(r);/'
mutant "a click finds the row as unscrolled"   wm/wm.c 's/^\tfor (int r = mtop; r < mrows \&\& row_shown(r); r++)/\tfor (int r = 0; r < mrows; r++)/'
mutant "no arrows"                             wm/wm.c 's/^\tif (mscr) {                     \/\* the arrows/\tif (0) { \/*/'
echo "o6menu: $n mutations of the menus caught"
