#!/bin/bash
# О39 o39bar: the top bar's keymap and clock (tests/o39bar/barmain.c) on the fonts' disk in Russian, the dark theme, keymaps
# EN RU UA there, EN RU on, Settings.mvx; the frames against ref/ (barcheck.py; O39BAR_UPDATE=1 MUTANTS=0 make o39bar: written, after a
# look), then the same test against broken sources of wm (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <settings.mvx>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; SET=$8
UPDATE=${O39BAR_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
OS=$SDK/os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
D=$T/disk0.img
cp "$O4/font.img" "$D"
"$SDK/tests/l10n/add_ru.sh" "$D"
mmd -i "$D" ::Programs ::System/Keymaps 2>/dev/null || true
mcopy -o -i "$D" "$SET" ::Programs/Settings.mvx
mcopy -o -i "$D" "$OS/locale/keymaps/RU.kmap" "$OS/locale/keymaps/UA.kmap" ::System/Keymaps/
mcopy -n -i "$D" ::System/Settings/locale.cfg "$T/locale.cfg"
printf 'keymaps = EN RU\nkeysw = ctrl+shift\n' >> "$T/locale.cfg"
mcopy -o -i "$D" "$T/locale.cfg" ::System/Settings/locale.cfg
printf 'theme = dark\n' | mcopy -o -i "$D" - ::System/Settings/look.cfg

passes() {   # $1 = .mvx
	rm -f -- "$T"/*_000.png "$O4/bar_check.txt"
	cp "$D" "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --rtc "2026-12-22 18:01:15" --frames 4000 --quiet --debug-fifo 8 > "$O4/bar39_out.txt" 2>&1) || true
	local o=$O4/bar39_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O39BAR END' "$o")" = 1 ] \
		&& grep -qx 'O39BAR END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/barcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/bar_check.txt" 2>&1
}

passes "$O4/o39bar.mvx" || { grep -v ' ok$' "$O4/bar39_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/bar_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/bar_fail"; mkdir -p "$O4/bar_fail"; cp "$T"/*.png "$O4/bar_fail/" 2>/dev/null || true; echo "o39bar: FAILED (frames: $O4/bar_fail)"; exit 1; }
grep -c ' ok$' "$O4/bar39_out.txt" | sed 's/^/o39bar: /; s/$/ checks ok/'
for k in k1 k2 c1 c2 c3 s1; do cp "$T/${k}_000.png" "$O4/bar_$k.png"; done
echo "o39bar: frames to look at: $O4/bar_k1.png .. bar_s1.png"
sed 's/^barcheck/o39bar/' "$O4/bar_check.txt"

n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o39bar: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o39bar: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o39bar: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a click on the keymap does nothing"   wm/wm.c 's/if (b) km_menu(); else keymap_next();/if (b) km_menu();/'
mutant "the keymaps' menu: all of them"       wm/wm.c 's/if (k \&\& !(lc.keymaps >> k \& 1)) continue;   \/\* EN always \*\//(void)0;/'
mutant "the current keymap not ticked"        wm/wm.c 's/k == c ? MV_MENU_CHECKED : 0, 1, 0);/0, 1, 0);/'
mutant "a keymap chosen there not selected"   wm/wm.c 's/{ mv_keymap_select(id - KM_SEL); bar_dirty = 1; return; }/{ return; }/'
mutant "the settings asked without a page"    wm/wm.c 's/id == KM_SET ? "kbd" : "time"/0/'
mutant "a click on the clock opens nothing"   wm/wm.c 's/if (b) clk_menu(); else cal_open();/if (b) clk_menu();/'
mutant "▶ goes back"                          wm/wm.c 's/cal_move(h == 1 ? -1 : 1);/cal_move(-1);/'
mutant "the wheel the other way"              wm/wm.c 's/if (m->wheel \&\& in) cal_move(-m->wheel);/if (m->wheel \&\& in) cal_move(m->wheel);/'
mutant "«Сегодня» does nothing"               wm/wm.c 's/else if (h == 3) { cal_today(); cal_paint(); }/else if (h == 3) { }/'
mutant "the clock again keeps it open"        wm/wm.c 's/if (!in) { if (!clk_hit(cx, cy) || !mfresh) menu_close(); continue; }/if (!in) { if (!clk_hit(cx, cy)) menu_close(); continue; }/'
mutant "the month from Sunday"                wm/wm.c 's/int64_t d0 = first - (first % 7 + 7 + 3) % 7;/int64_t d0 = first - (first % 7 + 7 + 4) % 7;/'
mutant "today not lit"                        wm/wm.c 's/if (dd == dn) { mv_fill/if (0) { mv_fill/'
mutant "the keymap not lit with its menu"     wm/wm.c 's/int km_lit = mopen == 3 \&\& sys_lit == 3,/int km_lit = 0,/'
echo "o39bar: $n mutants caught"
