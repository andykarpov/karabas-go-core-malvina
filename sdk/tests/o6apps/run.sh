#!/bin/bash
# О6.1 o6apps: "Все программы…" (Apps.mvx); five frames of its window compared pixel by pixel (appscheck.py),
# then the same test against broken sources (each must fail): the os's (ui.c, wm.c) and Apps.mvx's.
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>" <disk image> <apps rebuild>
# <apps rebuild>: a command that builds Apps.mvx from APPS_SRC=<source> into APPS_OUT=<path without .mvx> (make apps-mut).
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7; IMG=$8; REBUILD=$9; CARD=${10}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
OS=$SDK/os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/progs"
MTOOLS_SKIP_CHECK=1 mcopy -i "$IMG" ::Programs/*.mvx ::Programs/Games/*.mvx "$T/progs/"   # Б1.9: and the directory's (Games; not Games/Deep)

passes() {   # $1 = .mvx, $2 = image: exactly one "O6APPS END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	rm -f -- "$T"/a[1-6]_000.png
	cp "$2" "$T/disk.img"; cp "$CARD" "$T/card.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --sd2 none --sd2-alt "$T/card.img" --frames 5500 --quiet --debug-fifo 8 > "$O4/apps_out.txt" 2>&1) || true
	local o=$O4/apps_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O6APPS END' "$o")" = 1 ] \
		&& grep -qx 'O6APPS END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/appscheck.py" "$T" "$o" "$OS/ui/look.h" "$OS/wm/desk.h" "$SDK/fonts" "$T/progs" > "$O4/apps_frame.txt" 2>&1
}

passes "$O4/o6apps.mvx" "$IMG" || { grep -v ' ok$' "$O4/apps_out.txt" | grep -v '^EMU '; cat "$O4/apps_frame.txt"; for k in 1 2 3 4 5; do cp "$T/a${k}_000.png" "$O4/apps_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6apps: FAILED"; exit 1; }
grep -c ' ok$' "$O4/apps_out.txt" | sed 's/^/o6apps: /; s/$/ checks ok/'
for k in 1 2 3 4 5; do cp "$T/a${k}_000.png" "$O4/apps_look$k.png"; done; echo "o6apps: frames to look at: $O4/apps_look1.png .. 5"
grep '^cost:' "$O4/apps_out.txt" | sed 's/^/o6apps: /'
sed 's/^appscheck/o6apps/' "$O4/apps_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under sdk/ (apps/apps/apps.c: Apps.mvx rebuilt into the image; os/...: the kernel), $3 = sed script
	local src=$SDK/$2 base=$(basename "$2") obj
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6apps: mutation '$1' changed nothing"; exit 1; }
	case $2 in
	apps/apps/apps.c|apps/common/icon32.h)  # the header beside a copy of apps.c: that one is included
		[ "$base" = apps.c ] || sed "s,\.\./common/icon32,icon32," "$SDK/apps/apps/apps.c" > "$T/apps.c"
		cp "$IMG" "$T/m.img"
		$REBUILD APPS_SRC="$T/apps.c" APPS_OUT="$T/apps_m" > "$T/rebuild.txt" 2>&1 || { cat "$T/rebuild.txt"; echo "o6apps: mutation '$1' does not build"; exit 1; }
		MTOOLS_SKIP_CHECK=1 mcopy -o -i "$T/m.img" "$T/apps_m.mvx" ::System/Apps.mvx
		if passes "$O4/o6apps.mvx" "$T/m.img"; then echo "o6apps: mutation '$1' NOT caught"; exit 1; fi ;;
	*)
		obj=${base%.*}.o
		${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
		local objs="" o found=0
		for o in $OBJS; do
			if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
		done
		[ $found = 1 ] || { echo "o6apps: mutation '$1': no $obj in the image"; exit 1; }
		$LDCMD -o "$T/m.elf" $objs $LIBS
		python3 "$SDK/tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
		if passes "$T/m.mvx" "$IMG"; then echo "o6apps: mutation '$1' NOT caught"; exit 1; fi ;;
	esac
	n=$((n + 1))
}
mutant "the selection without its frame"     os/ui/ui.c 's/if (foc) frame(u, xx + 2, yy, g.cw - 4, g.sel, C(UI_ACC_L), 0);/(void)0;/'
mutant "a long name not cut"                 os/ui/ui.c 's/\tif (tw > maxw) {/\tif (0) {/'
mutant "the columns not in the middle"       os/ui/ui.c 's|g->ox = e->x + (p ? 0 : 1) + (room - g->cols \* g->cw) / 2;|g->ox = e->x + (p ? 0 : 1);|'
mutant "not scrolled to the selection"       os/ui/ui.c 's/if (r >= e->top + g.vis) e->top = r - g.vis + 1;/(void)0;/'
mutant "down: the next, not the row below"   os/ui/ui.c 's/v = v < 0 ? 0 : v + g.cols < n ? v + g.cols : v;/v = v < 0 ? 0 : v + 1 < n ? v + 1 : v;/'
mutant "a double click not Enter"            os/ui/ui.c 's/if (k == e->last_row \&\& ms - e->last_ms < DCLICK) {/if (0) {/'
mutant "a plain grid in a field"             os/ui/ui.c 's/int plain = (e->flags \& MV_UI_PLAIN) != 0;/int plain = 0;/'
mutant "the icons 32 not their own cells"    os/ui/ui.c 's/int big = !e->isz || e->isz >= 48, p/int big = 1, p/'
mutant "the programs not sorted"             apps/apps/apps.c 's/while (k > 0 \&\& strcmp(name\[k - 1\], name\[k\]) > 0) {/while (0) {/'
mutant "О23.4: the card's not listed"        apps/apps/apps.c 's/ card = 1; / /'
mutant "О23.4: on both: twice"               apps/apps/apps.c 's/^\t\tif (had) continue; /\t\t(void)had; /'
mutant "no common icon"                      apps/apps/apps.c 's/\treturn desk_win48;/\treturn big;/'
mutant "not a program listed"                apps/apps/apps.c 's/if (mvx2_info(path\[np\], name\[np\], sizeof name\[0\], 0, 0) < 0) continue;/mvx2_info(path[np], name[np], sizeof name[0], 0, 0);/'
mutant "the window kept after the start"     apps/apps/apps.c 's/if (r == 1 \&\& a.what == MV_UI_ENTER \&\& a.id == grid \&\& run(a.value)) break;/if (r == 1 \&\& a.what == MV_UI_ENTER \&\& a.id == grid) run(a.value);/'
mutant "Esc does nothing"                    apps/apps/apps.c 's/if (got \&\& e.type == MV_EV_KEY_DOWN \&\& e.key == K_ESC \&\& !e.mods) break;/(void)0;/'
mutant "the icons 32 not averaged by alpha"  apps/common/icon32.h 's/sr += (uint16_t)(m\[q\[i\] >> 8 \& 15\] << sh\[i\]);/sr += (uint16_t)(15 << sh[i]);/'
mutant "one alpha: not its own way"         apps/common/icon32.h 's/d\[y \* 32 + x\] = (uint16_t)(a0 | d9\[sr\] << 8 | d9\[sg\] << 4 | d9\[sb\]);/d[y * 32 + x] = (uint16_t)(a0 | d9[sr] << 8 | d9[sg] << 4 | d9[sg]);/'
mutant "the directories not read (Б1.9)"     apps/apps/apps.c 's/if (top \&\& de.name\[0\] != /if (0 \&\& de.name[0] != /'
mutant "the directories in Games read"     apps/apps/apps.c 's/if (top \&\& de.name\[0\] != /if (1 \&\& de.name[0] != /'
echo "o6apps: $n mutations of the grid and Apps.mvx caught"
