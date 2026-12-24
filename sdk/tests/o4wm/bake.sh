#!/bin/bash
# О4.4 o4bake: windows baked into the desktop; the frames of each change (bakecheck.py); then the same
# test against broken os/wm sources (each must fail).
#   bake.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: "O4BAKE END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	rm -rf -- "${T:?}/shots"; mkdir "$T/shots"
	(cd "$T/shots" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --frames 3000 --quiet --debug-fifo 8 > "$O4/bake_out.txt" 2>&1) || true
	local o=$O4/bake_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4BAKE END' "$o")" = 1 ] \
		&& grep -qx 'O4BAKE END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/bakecheck.py" "$T/shots" "$o" > "$O4/bake_frames.txt" 2>&1
}

passes "$O4/o4bake.mvx" || { grep -v ' ok$' "$O4/bake_out.txt" | grep -v '^EMU '; cat "$O4/bake_frames.txt"; echo "o4bake: FAILED"; exit 1; }
grep -c ' ok$' "$O4/bake_out.txt" | sed 's/^/o4bake: /; s/$/ checks ok/'
grep '^cost:' "$O4/bake_out.txt" | sed 's/^/o4bake: /'
sed 's/^bakecheck/o4bake/' "$O4/bake_frames.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4bake: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4bake: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4bake: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the layers before the desktop"     wm/wm.c '/^static void update/,/^}/s/^\tif (dmg.n \&\& desk\[0\]) {/\twrite_regs();\n\tif (dmg.n \&\& desk[0]) {/'
mutant "no baked shadow"                   wm/wm.c 's/^\t\tif (w->flags \& MV_WIN_SHADOW) bake_shadow(d, w, \&r);/\t\t(void)0;/'
mutant "the baked shadow a row off"        wm/wm.c 's/^#define SH_DY 6/#define SH_DY 5/'
mutant "the baked shadow not over what is there" wm/wm.c 's/{ uint16_t v = row\[x\]; row\[x\]/{ uint16_t v = 0x2106; row[x]/'
mutant "mv_win_update ignored"             wm/wm.c 's/^\t\t\tif (x1 > x0 \&\& y1 > y0) { struct brect b = { x0, y0, x1, y1 }; drawn(i, \&b); }/\t\t\t(void)0;/'
mutant "the hidden buffer left stale"      wm/wm.c 's/for (int k = 0; k < stale.n; k++) {/for (int k = 0; k < 0; k++) {/'
mutant "the stale part from the hidden buffer" wm/wm.c 's/mv_copy(desk\[front ^ 1\], x0, y0, desk\[front\],/mv_copy(desk[front ^ 1], x0, y0, desk[front ^ 1],/'
mutant "a moved baked window not redrawn"  wm/wm.c 's/if (differ32(\&want, \&w->bk, sizeof want)) {/if (empty_r(\&want) != empty_r(\&w->bk)) {/'
mutant "the focused window not on a layer" wm/wm.c 's/if (!bakeable(w) || ((zorder\[k\] == focus || zorder\[k\] == drag) \&\& seen <= lim)) deep = k;/if (!bakeable(w) || (zorder[k] == drag \&\& seen <= lim)) deep = k;/'
mutant "a window that needs a layer left deep" wm/wm.c 's/if (seen >= lim \&\& !bakeable(w)) {/if (0) {/'
mutant "translucent as the 8th"            wm/wm.c 's/if (w->shown \&\& bakeable(w) \&\& a < 255 \&\& need_layer_count() >= LAYERS) return MV_EBUSY;/(void)0;/'
mutant "a closed window not redrawn"       wm/wm.c '/^static void drop/,/^}/s/^\trect_add(\&dmg, \&w->bk);.*/\t(void)0;/'
mutant "a covered window baked all the same" wm/wm.c 's/^	if (!covered(i, \*r)) rect_add(\&dmg, r);/	if (1) rect_add(\&dmg, r);/'
mutant "what was drawn covered is lost"    wm/wm.c 's/^		if (!empty_r(\&w->late) \&\& !covered(zorder\[k\], w->late)) {/		if (0) {/'
mutant "a translucent window covers"       wm/wm.c 's/ \&\& c->alpha == 255 \&\&$/ \&\&/'
mutant "a dragged window covers"           wm/wm.c 's/if (c->shown \&\& zorder\[k\] != drag \&\&/if (c->shown \&\&/'
mutant "a hidden window covers"            wm/wm.c 's/if (c->shown \&\& zorder\[k\] != drag \&\&/if (zorder[k] != drag \&\&/'
mutant "a partly covered window as covered" wm/wm.c 's/ \&\& c->x + c->w >= r.x1 \&\& c->y + c->h >= r.y1) return 1;/) return 1;/'
mutant "MV_EV_VISIBLE again and again"     wm/wm.c 's/ w->unseen = un;$/ (void)un;/'
mutant "its program's own hiding told"     wm/wm.c 's/ || !(w->shown || w->mini)) continue;/) continue;/;s/uint8_t un = w->mini ||/uint8_t un = !w->shown ||/'
echo "o4bake: $n mutations of the baking caught"
