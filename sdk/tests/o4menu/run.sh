#!/bin/bash
# О4.7 o4menu: menus (the bar's, context, the submenu, the keys, the Dock's tooltip); five frames compared pixel by pixel (menucheck.py), then the same test
# against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4MENU END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/m[12345]_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/menu_out.txt" 2>&1) || true
	local o=$O4/menu_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4MENU END' "$o")" = 1 ] \
		&& grep -qx 'O4MENU END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/menucheck.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$OS/wm/menu.h" "$HERE/../../fonts" > "$O4/menu_frame.txt" 2>&1
}

passes "$O4/o4menu.mvx" || { grep -v ' ok$' "$O4/menu_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/menu_frame.txt"; for k in 1 2 3 4 5; do cp "$T/m${k}_000.png" "$O4/menu_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o4menu: FAILED"; exit 1; }
grep -c ' ok$' "$O4/menu_out.txt" | sed 's/^/o4menu: /; s/$/ checks ok/'
for k in 1 2 3 4 5; do cp "$T/m${k}_000.png" "$O4/menu_look$k.png"; done; echo "o4menu: frames to look at: $O4/menu_look1.png .. 5"
grep '^cost:\|^memory:' "$O4/menu_out.txt" | sed 's/^/o4menu: /'
sed 's/^menucheck/o4menu/' "$O4/menu_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4menu: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4menu: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4menu: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a grab left after a context menu"     wm/wm.c 's/grab = -1;                      \/\* the menu has the mouse now/(void)0; \/*/'
mutant "the held button not released"          wm/wm.c 's/if (grab >= 0 \&\& alive_win(grab))      \/\* the buttons held/if (0)      \/* the buttons held/'
mutant "F10 during a drag"                     wm/wm.c 's/desk_on \&\& bar_tn \&\& drag < 0 \&\& rsz < 0 \&\&/desk_on \&\& bar_tn \&\&/'
mutant "the menu not on layer 0"               wm/wm.c 's/^\tif (msurf) {                    \/\* О4.7/\tif (0) { \/* О4.7/'
mutant "the menu without its shadow"           wm/wm.c 's/(mshadow ? WIN_SHADOW : 0)/0/'
mutant "a disabled item chosen"                wm/wm.c 's/return k == -2 || (k >= 0 \&\& !(mm->it\[k\].flags \& (MV_MENU_SEP | MV_MENU_OFF)));/return k == -2 || (k >= 0 \&\& !(mm->it[k].flags \& MV_MENU_SEP));/'
mutant "the shortcuts not matched"             wm/wm.c 's/else taken = focus >= 0 \&\& menu_hotkey(k);/else taken = 0;/'
mutant "a shortcut's KEY_UP passed on"         wm/wm.c 's/\&= (uint8_t)~(1u << (k \& 7)); return; }/\&= (uint8_t)~(1u << (k \& 7)); }/'
mutant "a disabled item's shortcut"            wm/wm.c 's/!(it->flags \& (MV_MENU_SEP | MV_MENU_OFF | MV_MENU_SUB))/!(it->flags \& (MV_MENU_SEP | MV_MENU_SUB))/'
mutant "a dialog hides its program's menu"     wm/wm.c 's/if (wins\[i\].owner == wins\[focus\].owner \&\& wins\[i\].menu/if (0 \&\& wins[i].menu/'
mutant "a click outside keeps it open"         wm/wm.c 's/if (t < 0) menu_close();   \/\* outside/if (0) menu_close();   \/* outside/'
mutant "no submenu"                            wm/wm.c 's/^\tif (mm->it\[k\].flags \& MV_MENU_SUB) {/\tif (0) {/'
mutant "no way back from a submenu"            wm/wm.c 's/^\tif (k == -2) {                  \/\* back/\tif (0) { \/* back/'
mutant "Esc ignored"                           wm/wm.c 's/if (k == 0x29) { menu_close(); return; }/(void)0;/'
mutant "F10 not the menu's"                    wm/wm.c 's/if (k == 0x43 \&\&/if (k == 0x44 \&\&/'
mutant "the arrows stop on a disabled item"    wm/wm.c 's/^\t\t\tif (mon(r)) break;/\t\t\tbreak;/'
mutant "a focus change keeps it open"          wm/wm.c 's/^\tif (mopen) menu_close();        \/\* О4.7: a menu shuts/\t(void)0; \/*/'
mutant "a context menu's Esc silent"           wm/wm.c 's/else push_menu(w, 0);           \/\* a context menu/else (void)0; \/*/'
mutant "two context menus"                     wm/wm.c 's/if (mopen || sw_on || drag >= 0 || rsz >= 0) return MV_EBUSY;/if (sw_on || drag >= 0 || rsz >= 0) return MV_EBUSY;/'
mutant "a context menu under the screen"       wm/wm.c 's/if (mopen == 2 \&\& msub < 0 \&\& y + h > SH)/if (0)/'
mutant "a menu outlives its window"            wm/wm.c 's/if (mopen \&\& mwin == i) menu_close();/(void)0;/'
mutant "a window's menu memory kept"           wm/wm.c 's/if (w->menu) { menu_free(w->menu); w->menu = 0; }   \/\* after gone/(void)0; \/*/'
mutant "the tooltip at once"                   wm/wm.c 's/mv_time_us() - tip_t < 500000/mv_time_us() - tip_t < 0/'
mutant "no tooltip"                            wm/wm.c 's/if (it < 0 || tip_on || mopen ||/if (1 ||/'
mutant "a text cut inside a character"         wm/wm.c 's/while (l \&\& ((uint8_t)s->text\[l\] \& 0xC0) == 0x80) l--;/(void)0;/'
mutant "the shortcut's text"                   wm/wm.c 's/{ MV_MOD_CTRL, "Ctrl+" }/{ MV_MOD_CTRL, "Ctl+" }/'
mutant "the open title not lit"                wm/wm.c 's/if (on) mv_fill(base,/if (0) mv_fill(base,/'
mutant "a submenu's item after a plain one"    wm/wm.c 's/if (s->level == 2 \&\& !(k \&\&/if (0 \&\& !(k \&\&/'
mutant "a 9th title"                           wm/wm.c 's/++titles > 8/++titles > 9/'
mutant "an item with no id"                    wm/wm.c 's/\&\& !(s->flags \& MV_MENU_SUB) \&\& !s->id) return MV_EINVAL;/\&\& 0) return MV_EINVAL;/'
mutant "mv_win_menu_state ignored"             wm/wm.c 's/w->menu->it\[j\].flags = (uint16_t)/(void)(uint16_t)/'
mutant "the bar kept when the focus goes to none" wm/wm.c 's/^\t\tbar_dirty = 1;                  \/\* no window next/\t\t(void)0; \/* no window next/'
mutant "the Dock's line with no program"      wm/wm.c 's/^\tif (napps) mv_fill(base, \&(mv_rect_t){ (int16_t)(x + DOCK_G \/ 2)/\tif (1) mv_fill(base, \&(mv_rect_t){ (int16_t)(x + DOCK_G \/ 2)/'
echo "o4menu: $n mutations of the menus caught"
