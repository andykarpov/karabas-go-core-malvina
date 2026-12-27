#!/bin/bash
# О67 o67zx: the ZX Spectrum's pictures: zxpic.c on the PC (zxcheck.py: every kind, broken files, with the sanitizers), then View.mvx in the
# emulator (zxmain.c), its frames against ref/ (O67_UPDATE=1 make o67zx: written, after a look); then broken sources, each must fail.
#   run.sh <build dir> <emulator> "<view rebuild>" <fonts image>
set -e
. "$(dirname "$0")/../mutgate.sh"
O4=$1 EMU=$2 REBUILD=$3 FONTS=$4
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
VIEW=$SDK/apps/view
UPDATE=${O67_UPDATE:+--update}
export MTOOLS_SKIP_CHECK=1
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir "$T/all" "$T/show"
python3 "$HERE/gen.py" all "$T/all" > "$T/names"
python3 "$HERE/gen.py" show "$T/show"
host() {   # $1 = zxpic.c, $2 = --update
	gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I"$VIEW" -o "$T/zxhost" "$HERE/zxhost.c" "$1" || return 3
	python3 "$HERE/zxcheck.py" "$T/zxhost" "$T/all" "$T/names" "$HERE/want.txt" $2
}
cp "$FONTS" "$T/base.img"
mmd -i "$T/base.img" ::Programs ::Pics 2>/dev/null || true
mcopy -o -i "$T/base.img" "$VIEW/ru.cat" ::System/Locale/ru/view.cat
mcopy -i "$T/base.img" "$T/show/"* ::Pics/
passes() {   # $1 = View.mvx
	local o=$O4/o67zx_out.txt
	rm -f -- "$T"/*_000.png "$O4/o67zx_check.txt"
	cp "$T/base.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::Programs/View.mvx
	(cd "$T" && timeout "${O67_TIMEOUT:-120}" "$EMU" --load "$O4/o67zx.mvx" --disk "$T/disk.img" --frames 12000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$o" && grep -qx 'O67ZX END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	python3 "$HERE/../o65news/newscheck.py" "$o" "$T" "$HERE/ref" $UPDATE > "$O4/o67zx_check.txt" 2>&1
}
host "$VIEW/zxpic.c" $UPDATE | sed 's/^zxcheck/o67zx/'
[ "${PIPESTATUS[0]}" = 0 ] || { echo "o67zx: FAILED on the PC"; exit 1; }
passes "$O4/view.mvx" || { grep -v ' ok$' "$O4/o67zx_out.txt" | grep -v '^EMU ' | tail -20; cat "$O4/o67zx_check.txt" 2>/dev/null || true
	mkdir -p "$O4/o67zx"; cp "$T"/*_000.png "$O4/o67zx/" 2>/dev/null || true; echo "o67zx: FAILED (frames: $O4/o67zx)"; exit 1; }
mkdir -p "$O4/o67zx"; cp "$T"/*_000.png "$O4/o67zx/"
echo "o67zx: $(grep -c ' ok$' "$O4/o67zx_out.txt") checks ok; $(sed 's/^newscheck: //' "$O4/o67zx_check.txt")"
grep '^cost:' "$O4/o67zx_out.txt" | sed 's/^/o67zx: /'

n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o67zx: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
hmutant() {
	mut_gate "$VIEW/zxpic.c" || return 0
	broken "$1" "$2" "$VIEW/zxpic.c"
	local r=0
	host "$T/m.c" > "$T/m.txt" 2>&1 || r=$?
	[ $r != 0 ] || { echo "o67zx: mutation '$1' NOT caught"; exit 1; }
	[ $r != 3 ] || { cat "$T/m.txt"; echo "o67zx: mutation '$1' does not build"; exit 1; }
}
mutant() {
	mut_gate "$VIEW/view.c" || return 0
	broken "$1" "$2" "$VIEW/view.c"
	$REBUILD VIEW_SRC="$T/m.c" VIEW_OUT="$T/m" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o67zx: mutation '$1' does not build"; exit 1; }
	UPDATE= passes "$T/m.mvx" && { echo "o67zx: mutation '$1' NOT caught"; exit 1; }
	return 0
}
hmutant "two screens: one shown"         's/if (p->s\[1\].px) {/if (0) {/'
hmutant "bright: another bit"            's/a >> 3 \& 8) | (a \& 7), (a >> 3 \& 8)/a >> 4 \& 8) | (a \& 7), (a >> 3 \& 8)/'
hmutant "BSC: the sides not skipped"     's/if (side \&\& x == 64) x += 256;/(void)side;/'
hmutant "SXG: its size not checked"      's/|| w \* h \/ 8 \* (uint32_t)bpp > left) return 0;/) return 0;/'
hmutant "SCA: its size not checked"      's/if (at + 6912 > n) return 0;/(void)0;/'
hmutant "CHR: its size not checked"      's/|| 7 + (uint32_t)d\[4\] \* d\[5\] \* d\[6\] > n) return 0;/) return 0;/'
hmutant "the size of the file: any"      's/K\[k\].t == T_SCR ? !among(SCR, size)/K[k].t == T_SCR ? 0/'
mutant "not doubled"                     's/uint32_t m = p->twice ? 2 : 1,/uint32_t m = 1,/'
mutant "the window not grown"            's/	if (L.mul) {/	if (L.mul) mul = (uint32_t)L.mul;\n	if (0) {/'
mutant "grown: off the screen"           's/if (y > b) y = b;/(void)b;/'
mutant "the percents of the doubled one" 's/dw \* 100 \* mul + iw/dw * 100 + iw/'
mutant "over 200 %"                      's/ \&\& steps\[k\] <= 100 \* mul//'
mutant "a wrong header: no message"      's/L.err = MV_EINVAL; goto out;/L.err = MV_EIO; goto out;/'
mutant "the file's memory kept"          's/mv_alloc(w1 \* 4, 0)/mv_alloc(w1 * 2, 0)/'
[ $n = 0 ] || echo "o67zx: $n mutations caught"
