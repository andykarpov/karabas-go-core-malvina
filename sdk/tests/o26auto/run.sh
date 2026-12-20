#!/bin/bash
# О26 o26auto: the programs opened at the start, in the emulator (automain.c, autocheck.py; O26AUTO_UPDATE=1 O4_NO_MUTANTS=1
# make o26auto: the references written, after a look); then broken sources of wm, autostart.h and Settings (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Settings.mvx> <settings rebuild> <card> <cross> "<cflags>" "<ld>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5; CARD=$6; CROSS=$7; KCFLAGS=$8; LDCMD=$9; OBJS=${10}; LIBS=${11}
UPDATE=${O26AUTO_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
P=@@1M                                  # the card's partition
D=/disk/Programs
printf '# by hand\nrun = %s/Missing.mvx\nrun = %s/Clock.mvx\n  run=/disk/programs/CLOCK.mvx\nnothing\nrun = Paint.mvx\nrun = %s/Paint.mvx' $D $D $D > "$T/autostart.cfg"

passes() {   # $1 = the kernel test, $2 = Settings.mvx
	rm -f -- "$T"/*_000.png
	cp "$O4/font.img" "$T/disk.img"; cp "$CARD" "$T/sd2.img"
	mmd -i "$T/disk.img" ::Programs 2>/dev/null || true
	mcopy -i "$T/disk.img" "$2" ::Programs/Settings.mvx
	mcopy -i "$T/disk.img" "$O4/icon_paint.mvx" ::Programs/Paint.mvx
	mcopy -i "$T/disk.img" "$O4/icon_clock.mvx" ::Programs/Clock.mvx
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	mcopy -i "$T/disk.img" "$T/autostart.cfg" ::System/Settings/autostart.cfg
	mmd -i "$T/sd2.img$P" ::malvina ::malvina/Programs
	mcopy -i "$T/sd2.img$P" "$O4/icon_paint.mvx" ::malvina/Programs/Extra.mvx
	local o=$O4/o26auto_out.txt
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --sd2 "$T/sd2.img" --rtc "2026-12-20 18:01:00" \
		--frames 5000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$' "$o" && grep -qx 'O26AUTO END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/autocheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$o.chk" 2>&1
}
rm -f -- "$O4/o26auto_out.txt.chk"
R=0; passes "$TEST" "$APP" || R=1
rm -rf -- "${O4:?}/o26auto"; mkdir -p "$O4/o26auto"; cp "$T"/*_000.png "$O4/o26auto/" 2>/dev/null || true
[ $R = 0 ] || { grep -v ' ok$\|^EMU ' "$O4/o26auto_out.txt" | tail -40; cat "$O4/o26auto_out.txt.chk" 2>/dev/null || true; echo "o26auto: FAILED (frames: $O4/o26auto)"; exit 1; }
grep -c ' ok$' "$O4/o26auto_out.txt" | sed 's/^/o26auto: /; s/$/ checks ok/'
sed 's/^autocheck/o26auto/' "$O4/o26auto_out.txt.chk"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = the source under sdk/, $3 = sed script: wm.c and autostart.h (wm's and Settings' copy) or settings.c
	local src=$SDK/$2 base=$(basename "$2") k=$TEST a=$APP o objs=""
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	rm -rf -- "${T:?}/src"; mkdir "$T/src"
	sed "$3" "$src" > "$T/src/$base"
	cmp -s "$src" "$T/src/$base" && { echo "o26auto: mutation '$1' changed nothing"; exit 1; }
	if [ "$base" != settings.c ]; then
		[ "$base" = wm.c ] || cp "$SDK/os/wm/wm.c" "$T/src/wm.c"   # beside its autostart.h: that one is included
		${CROSS}gcc -I"$SDK/os/wm" $KCFLAGS -Wno-error -w -I"$SDK/os/kernel" -c -o "$T/wm.o" "$T/src/wm.c"
		for o in $OBJS; do [ "$(basename "$o")" = wm.o ] && objs="$objs $T/wm.o" || objs="$objs $o"; done
		$LDCMD -o "$T/m.elf" $objs $LIBS
		python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
		k=$T/k.mvx
	fi
	if [ "$base" != wm.c ]; then
		[ "$base" = settings.c ] || cp "$SDK/apps/settings/settings.c" "$T/src/settings.c"
		$REBUILD SET_SRC="$T/src/settings.c" SET_OUT="$T/m" > /dev/null 2>&1 || { echo "o26auto: mutation '$1' does not build"; exit 1; }
		a=$T/m.mvx
	fi
	if passes "$k" "$a"; then echo "o26auto: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
H=os/wm/autostart.h; S=apps/settings/settings.c
mutant "the same path twice"            $H 's/ \&\& as_find(l, p) < 0) memcpy/) memcpy/'
mutant "the letters' case matters"      $H 's/!strcasecmp(l->path\[i\], path)/!strcmp(l->path[i], path)/'
mutant "the wrong one taken out"        $H 's/memmove(l->path\[i\], l->path\[i + 1\]/memmove(l->path[0], l->path[1]/'
mutant "a full list written over"       $H 's/if (l->n >= AS_MAX) return MV_ENOSPC;/if (l->n >= AS_MAX) l->n--;/'
mutant "no waiting for the window"      os/wm/wm.c 's/k < 300 \&\& !up \&\& __mv_alive(p); k++/k < 0 \&\& !up \&\& __mv_alive(p); k++/'
mutant "a missing file ends the start"  os/wm/wm.c 's/if (p <= 0) continue;/if (p <= 0) break;/'
mutant "the Dock's mark not shown"      os/wm/wm.c 's/as_find(\&autos, dock_path) >= 0 ? MV_MENU_CHECKED : 0/0/'
mutant "the Dock does nothing"          os/wm/wm.c 's/else if (id == DOCK_AUTO/else if (0/'
mutant "the choice does not follow"     $S 's/	k = as_find(\&as, keep);/	k = -1;/'
mutant "up is down"                     $S 's/b == 2 ? k - 1 : k + 1/b == 2 ? k + 1 : k - 1/'
mutant "not looked at again"            $S 's/page == P_START \&\& mv_time_us() - as_at/0 \&\& mv_time_us() - as_at/'
mutant "the list's own offered again"   $S 's/int had = as_find(\&as, p.path) >= 0;/int had = 0;/'
mutant "the card's programs forgotten"  $S 's/^	progs_in("\/sd2.*$/	(void)0;/'
mutant "the dialog not sorted"          $S 's/strcmp(progs\[k - 1\].name, p.name) > 0/0/'
mutant "a missing file not grey"        $S 's/r < 0 ? MV_UI_ROW_OFF : 0/0/'
echo "o26auto: $n mutants caught"
