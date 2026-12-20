#!/bin/bash
# О27 o27look: the look of the system, in the emulator (lookmain.c, lookcheck.py; O27LOOK_UPDATE=1 O4_NO_MUTANTS=1
# make o27look: the references written, after a look); then broken sources of wm, ui and Settings (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Settings.mvx> <settings rebuild> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; CROSS=$6; KCFLAGS=$7; LDCMD=$8; OBJS=$9; LIBS=${10}
UPDATE=${O27LOOK_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
printf '# by hand\ntheme = dark\nfont = tiny\nnothing\nwindow = 3\n' > "$T/look.cfg"

passes() {   # $1 = the kernel test, $2 = Settings.mvx
	rm -f -- "$T"/*_000.png
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mcopy -i "$T/disk.img" "$2" ::Programs/Settings.mvx
	mcopy -i "$T/disk.img" "$O4/icon_paint.mvx" ::Programs/Paint.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	mcopy -i "$T/disk.img" "$T/look.cfg" ::System/Settings/look.cfg
	local o=$O4/o27look_out.txt
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --rtc "2026-12-20 18:01:00" \
		--frames 5000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$' "$o" && grep -qx 'O27LOOK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/lookcheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$o.chk" 2>&1
}
rm -f -- "$O4/o27look_out.txt.chk"
R=0; passes "$TEST" "$APP" || R=1
rm -rf -- "${O4:?}/o27look"; mkdir -p "$O4/o27look"; cp "$T"/*_000.png "$O4/o27look/" 2>/dev/null || true
[ $R = 0 ] || { grep -v ' ok$\|^EMU ' "$O4/o27look_out.txt" | tail -40; cat "$O4/o27look_out.txt.chk" 2>/dev/null || true; echo "o27look: FAILED (frames: $O4/o27look)"; exit 1; }
grep -c ' ok$' "$O4/o27look_out.txt" | sed 's/^/o27look: /; s/$/ checks ok/'
sed 's/^lookcheck/o27look/' "$O4/o27look_out.txt.chk"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the source under sdk/, $3 = sed script: os/wm/wm.c, os/ui/ui.c or settings.c
	local src=$SDK/$2 base=$(basename "$2") k=$TEST a=$APP o objs=""
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	rm -rf -- "${T:?}/src"; mkdir "$T/src"
	sed "$3" "$src" > "$T/src/$base"
	cmp -s "$src" "$T/src/$base" && { echo "o27look: mutation '$1' changed nothing"; exit 1; }
	if [ "$base" != settings.c ]; then
		${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -I"$SDK/apps/files" -c -o "$T/m.o" "$T/src/$base"
		for o in $OBJS; do [ "$(basename "$o")" = "${base%.c}.o" ] && objs="$objs $T/m.o" || objs="$objs $o"; done
		$LDCMD -o "$T/m.elf" $objs $LIBS
		python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
		k=$T/k.mvx
	else
		$REBUILD SET_SRC="$T/src/settings.c" SET_OUT="$T/m" > /dev/null 2>&1 || { echo "o27look: mutation '$1' does not build"; exit 1; }
		a=$T/m.mvx
	fi
	if passes "$k" "$a"; then echo "o27look: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
W=os/wm/wm.c; U=os/ui/ui.c; S=apps/settings/settings.c
mutant "the theme lost when the Dock turns"   $W 's/, dark = l->dark != look.dark, small/, dark = l->dark != look.dark \&\& !dock, small/'
mutant "the font lost when the Dock turns"    $W 's/, small = l->small != look.small, over/, small = l->small != look.small \&\& !dock, over/'
mutant "any place of the Dock taken"          $W 's/l->dock > MV_DOCK_RIGHT/0/'
mutant "look.cfg not read"                    $W 's/int32_t fd = look_safe() ? -1 : mv_open(look_cfg, MV_O_RDONLY, 0);/int32_t fd = -1;/'
mutant "an old program dark inside"           $W 's/.flags \& K_TF_LOOK ? look.dark/.flags | 1 ? look.dark/'
mutant "the file without the Dock's place"    $W 's/look.dock == MV_DOCK_LEFT ? "left" : look.dock == MV_DOCK_RIGHT ? "right" : "bottom"/"bottom"/'
mutant "no event of the look"                 $W 's/push(i, MV_EV_LOOK, 0, 0);/(void)0;/'
mutant "the maximised window stays"           $W 's/	if (over)$/	if (0)/'
mutant "the title's height stays 24"          $W 's/		w->h += tb1 - tb0;/		w->h += 0;/'
mutant "the frames not drawn again"           $W 's/if (small || dark) for (int i = 0; i < WMAX; i++) deco_paint(i);/(void)0;/'
mutant "the old strip not freed"              $W 's/^		free_later(strip);$/		(void)0;/'
mutant "ui keeps its look"                    $U 's/^	look_take(u);.*$/	(void)0;/'
mutant "the page does nothing"                $S 's/if (page == P_LOOK \&\& look_act(\&a)) continue;/(void)0;/'
mutant "the page does not follow the menu"    $S 's/if (e.type == MV_EV_LOOK \&\& page == P_LOOK) look_show();/(void)0;/'
echo "o27look: $n mutants caught"
