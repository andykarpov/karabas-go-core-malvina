#!/bin/bash
# О31 o31about: the window "About" of every program (aboutmain.c, aboutcheck.py; O31_UPDATE=1 O4_NO_MUTANTS=1 make o31about:
# the references written, after a look - also after a new version of a program: it is in the window); then broken about.h
# (each must fail), with the chess alone.
#   run.sh <build dir> <emulator> <kernel test .mvx> "<chess rebuild>" "<play rebuild>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; CHESS=$4; PLAY=$5
UPDATE=${O31_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

disk() {     # the packages built here (kind app or game, not "outside"), "$@": only these
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs ::Programs/Games 2>/dev/null || true
	: > "$T/about.lst"
	local d id a b
	for d in "$SDK"/packages/*/; do
		id=$(basename "$d")
		[ $# = 0 ] || [[ " $* " == *" $id "* ]] || continue
		grep -q '^file build/' "$d/package.txt" || continue
		[ "$id" != shick ] && [ "$id" != lora ] || continue       # О57.10, О58: a demo's starter is a question window without a menu, no "About" in it
		while read -r _ a b; do
			case $b in System/Locale/*) continue;; esac
			mmd -i "$T/disk.img" "::$(dirname "$b")" 2>/dev/null < /dev/null || true
			mcopy -o -i "$T/disk.img" "$SDK/../$a" "::$b" < /dev/null
			case $b in *.mvx) echo "$id /disk/$b" >> "$T/about.lst";; esac
		done < <(grep '^file ' "$d/package.txt")
	done
	"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$T/about.lst" ::about.lst
	N=$(($(wc -l < "$T/about.lst") + 3))
}
passes() {
	rm -f -- "$T"/*_000.png "$T"/now_*.png
	local o=$O4/o31about_out.txt
	(cd "$T" && timeout "${O4_TIMEOUT:-200}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-21 18:01:00" \
		--frames 12000 --quiet --debug-fifo 8 --usb-net 127.0.0.1:1 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|CRASH\|mv_free:\|  WRONG$' "$o" && grep -qx 'O31ABOUT END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/aboutcheck.py" "$o" "$T" "$HERE/ref" "$N" $UPDATE > "$o.chk" 2>&1
}
rm -f -- "$O4/o31about_out.txt.chk"
disk
R=0; passes || R=1
rm -rf -- "${O4:?}/o31about"; mkdir -p "$O4/o31about"; cp "$T"/*_000.png "$T"/now_*.png "$O4/o31about/" 2>/dev/null || true
[ $R = 0 ] || { grep -v ' ok$\|^EMU \|^ABOUTSHOT' "$O4/o31about_out.txt" | tail -40; cat "$O4/o31about_out.txt.chk" 2>/dev/null || true; echo "o31about: FAILED (frames: $O4/o31about)"; exit 1; }
grep -c ' ok$' "$O4/o31about_out.txt" | sed 's/^/o31about: /; s/$/ checks ok/'
sed 's/^aboutcheck/o31about/' "$O4/o31about_out.txt.chk"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
disk chess play
amut() {     # $1 = what, $2 = sed script of about.h: the chess and the player built with it
	local src=$SDK/os/include/about.h
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	rm -rf -- "${T:?}/src"; mkdir "$T/src"
	sed "$2" "$src" > "$T/src/about.h"
	cmp -s "$src" "$T/src/about.h" && { echo "o31about: mutation '$1' changed nothing"; exit 1; }
	cp "$SDK/apps/chess/chess.c" "$SDK/apps/play/play.c" "$T/src/"        # about.h beside them is taken first
	$CHESS CHESS_SRC="$T/src/chess.c" CHESS_OUT="$T/mc" > "$T/mut.log" 2>&1 && $PLAY PLAY_SRC="$T/src/play.c" PLAY_OUT="$T/mp" >> "$T/mut.log" 2>&1 \
		|| { tail -5 "$T/mut.log"; echo "o31about: mutation '$1' does not build"; exit 1; }
	mcopy -o -i "$T/disk.img" "$T/mc.mvx" ::Programs/Games/Chess.mvx
	mcopy -o -i "$T/disk.img" "$T/mp.mvx" ::Programs/Play.mvx
	if passes; then echo "o31about: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
amut "no version"                       's/if (k < n) snprintf/if (0) snprintf/'
amut "no icon"                          's/if (h.icon \&\& /if (0 \&\& /'
amut "the width not by the lines"       's/part\[p\]\[i\], -1) + 20) > ww) ww = t;/part[p][i], -1) + 20) > ww) ww = ww;/'
amut "the look changed: as it was"      's/{ again = 1; break; }/continue;/'
amut "Esc does nothing"                 's/ || e.key == 0x28)) break;/ \&\& e.key == 0x28)) break;/;s/MV_UI_DEFAULT | MV_UI_CANCEL/MV_UI_DEFAULT/'
amut "the cross does nothing"           's/e.type == MV_EV_CLOSE) break;/e.type == MV_EV_CLOSE) continue;/'
amut "the icon not freed"               's/^	free(px);$//'
amut "the picture not freed"            's/mv_surface_free(ic);/(void)0;/'
echo "o31about: $n mutants caught"
