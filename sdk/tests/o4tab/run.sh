#!/bin/bash
# О4.7 o4tab: Alt+Tab and the clipboard (Alt+Tab by the last focus, Tab / Shift+Tab, Esc, the Tab not the programs'); the frame compared pixel by pixel (tabcheck.py), then the same test
# against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4TAB END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/t?_000.png "$O4/tab_frame.txt"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/tab_out.txt" 2>&1) || true
	local o=$O4/tab_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4TAB END' "$o")" = 1 ] \
		&& grep -qx 'O4TAB END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/tabcheck.py" "$T" "$o" "$OS/wm/desk.h" "$OS/wm/frame.h" "$HERE/../../fonts" "$O4" > "$O4/tab_frame.txt" 2>&1
}

passes "$O4/o4tab.mvx" || { grep -v ' ok$' "$O4/tab_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/tab_frame.txt"; for k in 1 2 3 4; do cp "$T/t${k}_000.png" "$O4/tab_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o4tab: FAILED"; exit 1; }
grep -c ' ok$' "$O4/tab_out.txt" | sed 's/^/o4tab: /; s/$/ checks ok/'
for k in 1 2 3 4; do cp "$T/t${k}_000.png" "$O4/tab_look$k.png"; done; echo "o4tab: frames to look at: $O4/tab_look1.png, tab_look2.png"
grep '^cost:\|^memory:' "$O4/tab_out.txt" | sed 's/^/o4tab: /'
sed 's/^tabcheck/o4tab/' "$O4/tab_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4tab: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4tab: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4tab: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "not by the last focus"                  wm/wm.c 's/for (int b = a; b > 0 \&\& rec\[b\] > rec\[b - 1\]; b--)/for (int b = a; b > 0 \&\& rec[b] < rec[b - 1]; b--)/'
mutant "the first Tab the focused one"           wm/wm.c 's/sw_sel = sw_n > 1 ? (back ? sw_n - 1 : 1) : 0;/sw_sel = 0;/'
mutant "Shift+Tab forward"                       wm/wm.c 's/sw_sel = (sw_sel + (back ? sw_n - 1 : 1)) % sw_n;/sw_sel = (sw_sel + 1) % sw_n;/'
mutant "Esc goes too"                            wm/wm.c 's/if (k == 0x29) sw_done(0);      \/\* Esc/if (k == 0x29) sw_done(1);      \/* Esc/'
mutant "Alt released: nothing"                   wm/wm.c 's/\&\& !(mods \& MV_MOD_ALT)) sw_done(1);/\&\& !(mods \& MV_MOD_ALT)) sw_done(0);/'
mutant "the Tab to the program too"              wm/wm.c 's/^\tif (sw_key(k, up)) return;      \/\* О4.7: Alt+Tab/\tif (sw_key(k, up) \&\& 0) return;      \/* О4.7/'
mutant "the menu left open"                      wm/wm.c 's/if (mopen) menu_close();        \/\* the switcher instead/(void)0; \/*/'
mutant "no shadow"                               wm/wm.c 's/msurf = s; mshadow = 1;/msurf = s; mshadow = 0;/'
mutant "a press leaves Alt+Tab shown"         wm/wm.c 's/sw_done(0);             \/\* О4.7: a press/(void)0;             \/* О4.7: a press/'
mutant "a long name not cut"                  wm/wm.c 's/if (tw > SW_NAME) {/if (0) {/'
mutant "the switcher not in the middle"        wm/wm.c 's/my = (SH - h) \/ 2;/my = 380;/'
mutant "the clipboard's type not compared"    wm/wm.c 's/!clip_type\[0\] || strncmp(clip_type, q->out2, CLIP_TYPE)/!clip_type[0]/'
mutant "the clipboard copied past the buffer"  wm/wm.c 's/uint32_t n = clip_len < (uint32_t)q->b ? clip_len : (uint32_t)q->b;/uint32_t n = clip_len;/'
mutant "the old record's memory kept"          wm/wm.c 's/^\t\tif (clip_data) mv_free(clip_data);$/\t\t(void)0;/'
mutant "no size limit"                         wm/wm.c 's/|| bytes > CLIP_MAX) return MV_EINVAL;/) return MV_EINVAL;/'
mutant "Alt+Tab: the common icon for all"        wm/wm.c 's/^\t\tif (ic) mv_blend(s, x + (SW_CELL - 48) \/ 2, 16, ic,/\t\tif (0) mv_blend(s, x + (SW_CELL - 48) \/ 2, 16, ic,/'
mutant "the Dock: the common icon for all"       wm/wm.c 's/^\t\tif (s) mv_blend(base, x + off, y + top, s,/\t\tif (0) mv_blend(base, x + off, y + top, s,/'
mutant "no icon: an empty one, not the common"   wm/wm.c 's/if (src \&\& (s = mv_surface_new(48, 88/if ((s = mv_surface_new(48, 88/'
mutant "the icons never freed"                   wm/wm.c 's/if (ics\[k\].proc == p) { if (ics\[k\].s) free_later(ics\[k\].s);/if (ics[k].proc == p) {/'
mutant "the Dock's 24 from one pixel of four"    wm/wm.c 's/static void half24(const uint8_t \*ic, uint8_t \*h) { shrink(ic, h, 2); }/static void half24(const uint8_t *ic, uint8_t *h) { for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { h[(y * 24 + x) * 2] = ic[(2 * y * 48 + 2 * x) * 2]; h[(y * 24 + x) * 2 + 1] = ic[(2 * y * 48 + 2 * x) * 2 + 1]; } }/'
mutant "the Dock's 24: colours not by alpha"     wm/wm.c 's/sc\[0\] += mul16(q\[0\] \& 15, a);/sc[0] += mul16(q[0] \& 15, a ? 15 : 0);/'
mutant "the loader's icon not kept"              exec/proc.c 's/procs\[id \& 0xFF\].started = 1; procs\[id \& 0xFF\].icon = icon;/procs[id \& 0xFF].started = 1;/'
mutant "over 7: no sides, no count"             wm/wm.c 's/int more = sw_n > SW_MAX, pad/int more = 0, pad/'
mutant "over 7: the sides lit both"              wm/wm.c 's/int lit = side ? first + m < sw_n : first > 0;/int lit = 1;/'
mutant "over 7: the count from 0"                wm/wm.c 's/T(30, "%d of %d"), sw_sel + 1, sw_n);/T(30, "%d of %d"), sw_sel, sw_n);/'
mutant "the count: one number only"              wm/wm.c 's/if (f\[0\] == .%. \&\& f\[1\] == .d. \&\& k < 2) {/if (f[0] == 0x25 \&\& f[1] == 0x64 \&\& k < 1) {/'
echo "o4tab: $n mutations of Alt+Tab and the clipboard caught"
