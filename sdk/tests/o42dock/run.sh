#!/bin/bash
# О42 o42dock: the Dock's icons moved, in the emulator (movemain.c, movecheck.py; O42_UPDATE=1 MUTANTS=0 make o42dock: the
# references written, after a look); then broken sources of wm (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
UPDATE=${O42_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
D=$T/disk0.img
cp "$O4/font.img" "$D"
"$SDK/tests/l10n/add_ru.sh" "$D"
mmd -i "$D" ::Programs 2>/dev/null || true
mcopy -o -i "$D" "$O4/icon_clock.mvx" ::Programs/Clock.mvx
mcopy -o -i "$D" "$O4/icon_paint.mvx" ::Programs/Paint.mvx
mcopy -o -i "$D" "$O4/settings.mvx" ::Programs/Settings.mvx
mcopy -o -i "$D" "$O4/calc.mvx" ::Programs/Calc.mvx
printf 'pin = /disk/Programs/%s.mvx\n' Clock Missing Paint Settings Gone | mcopy -o -i "$D" - ::System/Settings/dock.cfg

passes() {   # $1 = the kernel test
	rm -f -- "$T"/*_000.png "$O4/o42_check.txt"
	cp "$D" "$T/disk.img"
	local o=$O4/o42_out.txt
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --rtc "2026-12-23 09:30:05" \
		--frames 6000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$' "$o" && grep -qx 'O42DOCK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/movecheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o42_check.txt" 2>&1
}
R=0; passes "$O4/o42dock.mvx" || R=1
rm -rf -- "${O4:?}/o42dock"; mkdir -p "$O4/o42dock"; cp "$T"/*_000.png "$O4/o42dock/" 2>/dev/null || true
[ $R = 0 ] || { grep -v ' ok$\|^EMU ' "$O4/o42_out.txt" | tail -40; cat "$O4/o42_check.txt" 2>/dev/null || true; echo "o42dock: FAILED (frames: $O4/o42dock)"; exit 1; }
echo "o42dock: $(grep -c ' ok$' "$O4/o42_out.txt") checks ok; $(sed 's/^movecheck: //' "$O4/o42_check.txt")"
grep '^cost:' "$O4/o42_out.txt" | sed 's/^/o42dock: /'

n=0
mutant() {   # $1 = what, $2 = wm.c or dockmove.h, $3 = sed script
	mut_gate "$SDK/os/wm/$2" || return 0
	rm -rf -- "${T:?}/src"; mkdir "$T/src"
	cp "$SDK/os/wm/wm.c" "$SDK/os/wm/dockmove.h" "$T/src/"
	sed -i "$3" "$T/src/$2"
	cmp -s "$SDK/os/wm/$2" "$T/src/$2" && { echo "o42dock: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$T/src" -I"$SDK/os/wm" $KCFLAGS -Wno-error -w -c -o "$T/m.o" "$T/src/wm.c"
	local o objs=""
	for o in $OBJS; do [ "$(basename "$o")" = wm.o ] && objs="$objs $T/m.o" || objs="$objs $o"; done
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o42dock: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
UPDATE=
mutant "a click on the press"                 wm.c 's/dock_press(dock_at(cx, cy));/{ dock_press(dock_at(cx, cy)); dock_click(dk_item); }/'
mutant "a click after a carry"                dockmove.h 's/^	if (off || moved) pin_move/	dock_click(it); if (off || moved) pin_move/'
mutant "lifted at once"                       dockmove.h 's/#define DK_NEAR 5/#define DK_NEAR 3/'
mutant "the old place in dock.cfg"            dockmove.h 's/if (pins_ok \&\& pin_place(path, next)) pins_save();/if (pins_ok) pin_place(path, next);/'
mutant "dock.cfg not read again"              dockmove.h 's/^	if (pins_ok \&\& pin_place(path, next)) pins_save();/	pins_save(); npins = 0;/'
mutant "put after the missing files"          dockmove.h 's/for (j = npins; j > 0 \&\& !pins\[j - 1\].present; j--) ;/j = npins;/'
mutant "Esc does nothing"                     wm.c 's/if (k == 0x29) dock_cancel();/(void)0;/'
mutant "carried off: it stays"                dockmove.h 's/if (dk_can \&\& out) off = dk_pinned;/if (dk_can \&\& out) off = 0;/'
mutant "a program not pinned taken off"       dockmove.h 's/if (dk_can \&\& out) off = dk_pinned;/if (dk_can \&\& out) off = 1;/'
mutant "a second copy moved"                  dockmove.h 's/(npins < PIN_MAX \&\& pin_find(dk_path) < 0)/1/'
mutant "the free cell not there"              wm.c 's/if (k == dk_slot) return -1; if (k > dk_slot) k--;/(void)0;/'
mutant "the slide never ends"                 dockmove.h 's/if (dk_el >= DK_SLIDE_US) dk_an = 0;/(void)0;/'
mutant "the tip always at the right"          dockmove.h 's/> SW ? -1 : 1;/> SW ? 1 : 1;/'
mutant "the carried picture not freed"        dockmove.h 's/^	if (dk_surf) free_later(dk_surf);/	(void)0;/'
mutant "the programs' change not followed"    wm.c 's/if (other) { dock_dirty = 1; dk_find(); }/if (other) dock_dirty = 1;/'
mutant "a hidden Dock goes"                   wm.c 's/int on = edge || dk_item >= 0 ||/int on = edge ||/'
mutant "a press kept under a menu"            wm.c 's/if (mopen || sw_on) dock_cancel();/(void)0;/'
mutant "forward by two"                       dockmove.h 's/how == 2 ? k + 2 : 0/how == 2 ? k + 3 : 0/'
mutant "the last row not grey"                wm.c 's/mv \&\& it < pins_shown() - 1 ? 0 : MV_MENU_OFF/0/'
mutant "a side Dock's words"                  wm.c 's/DOCK_SIDE ? T(26, "Move up") :/0 ? T(26, "Move up") :/'
echo "o42dock: $n mutants caught"
