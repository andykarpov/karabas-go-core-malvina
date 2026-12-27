#!/bin/bash
# О7.3 o7view: View.mvx («Просмотр») on the fonts' disk in Russian with /disk/Pics of viewcheck.py (tests/o7view/viewmain.c);
# its frames compared pixel by pixel (viewcheck.py), then the same test against broken sources of View (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <View.mvx> <view rebuild>
# <view rebuild>: builds View.mvx from VIEW_SRC=<source> into VIEW_OUT=<path without .mvx> (make view-mut)
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

TJ=$SDK/third_party/tjpgd-R0.03
gcc -O2 -I"$TJ" -o "$T/tjref" "$SDK/tests/o7img/tjref.c" "$TJ/tjpgd.c"
python3 "$HERE/viewcheck.py" make "$T/pics" "$T/tjref"

passes() {   # $1 = View.mvx: exactly one "O7VIEW END 0 WRONG", the kernel halts, no panic; the frames right
	rm -f -- "$T"/*_000.png "$O4/view_frame.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs ::Pics 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/View.mvx
	mcopy -i "$T/disk.img" "$T/pics/z.png" "$T/pics/notes.txt" "$T/pics/c.jpg" "$T/pics/a.png" "$T/pics/b.bmp" ::Pics/   # not by name: View sorts
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 12000 --quiet --debug-fifo 8 > "$O4/view_out.txt" 2>&1) || true
	local o=$O4/view_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7VIEW END' "$o")" = 1 ] \
		&& grep -qx 'O7VIEW END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/viewcheck.py" check "$T/pics" "$T" "$o" "$SDK/fonts" > "$O4/view_frame.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/view_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/view_frame.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/view_fail"; mkdir -p "$O4/view_fail"; cp "$T"/*.png "$O4/view_fail/" 2>/dev/null || true; echo "o7view: FAILED (frames: $O4/view_fail)"; exit 1; }
grep -c ' ok$' "$O4/view_out.txt" | sed 's/^/o7view: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9; do cp "$T/v${k}_000.png" "$O4/view_v$k.png"; done
echo "o7view: frames to look at: $O4/view_v1.png .. v9.png"
grep '^cost:' "$O4/view_out.txt" | sed 's/^/o7view: /'
sed 's/^viewcheck/o7view/' "$O4/view_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/view/view.c: View.mvx rebuilt
	mut_gate "$SDK/apps/view/view.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/apps/view/view.c" > "$T/view.c"
	cmp -s "$SDK/apps/view/view.c" "$T/view.c" && { echo "o7view: mutation '$1' changed nothing"; exit 1; }
	$REBUILD VIEW_SRC="$T/view.c" VIEW_OUT="$T/m" > /dev/null 2>&1 || { echo "o7view: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "o7view: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "fit: not the centre rule"            's|uint32_t o = (2 \* x + 1) \* dw / (2 \* iw);|uint32_t o = x * dw / iw;|'
mutant "rows: not the centre rule"           's|int32_t oy = (int32_t)((2 \* red_y + 1) \* dh / (2 \* ih));|int32_t oy = (int32_t)(red_y * dh / ih);|'
mutant "averages not rounded"                's|uint32_t c = mul16u(xcnt\[x\], rows), h = c / 2;|uint32_t c = mul16u(xcnt[x], rows), h = 0;|'
mutant "divided: not rounded"                's|outb\[x\] = (uint16_t)(div16((a\[0\] >> 11) + h, c) << 11|outb[x] = (uint16_t)(div16((a[0] >> 11), c) << 11|'
mutant "shifted: the rows not counted"       's|uint8_t k = (uint8_t)(xsh\[x\] + rsh);|uint8_t k = (uint8_t)xsh[x];|'
mutant "green: a field off"                  's|q\[1\] += v \& 0x07E0;|q[1] += v \& 0x07C0;|'
mutant "bottom up: reduced before its rows"   's|	if (y0 <= L.top \&\& y1 > L.top) L.top = y1;|	L.top = y1;|'
mutant "fit's height not rounded"            's/dh = (uint32_t)(((uint64_t)ih \* (uint32_t)mw + iw \/ 2) \/ iw);/dh = (uint32_t)(((uint64_t)ih * (uint32_t)mw) \/ iw);/'
mutant "the picture not in the middle"       's/int32_t x = (int32_t)dw <= aw ? (aw - (int32_t)dw) \/ 2 : 0,/int32_t x = 0,/'
mutant "no bars"                             's/if (!hbar \&\& (int32_t)dw > aw) { hbar = 1; ah -= BAR; }/(void)0;/'
mutant "scrolled the other way"              's/case 0x51: scroll(0, 40); break;/case 0x51: scroll(0, -40); break;/'
mutant "smaller: a step skipped"             's/if (steps\[k\] < now) { zoom(0, steps\[k\]); return; }/if (steps[k] < now) { zoom(0, steps[k ? k - 1 : 0]); return; }/'
mutant "100 %: not 100"                      's/case M_100: zoom(0, 100); break;/case M_100: zoom(0, 67); break;/'
mutant "the zoom keeps no middle"            's/	sx = (int32_t)(cx \* dw \/ 1000) - aw \/ 2;/	sx = 0;/'
mutant "the zoom stops part way"             's|	if (red_y >= t \|\| now - red_shown >= 100000) { red_shown = now; redraw_new(); }|	if (now - red_shown >= 100000) { red_shown = now; redraw_new(); }|'
mutant "new rows: not put"                   's/	mv_copy(s, pic_x, pic_y + y0 - top, src, \&from);/	(void)from;/'
mutant "new rows: the drawing's place not checked" 's/memcmp(now, drawn, sizeof now)/0/'
mutant "no dark right of the picture"        's/		if (x + cw < aw) mv_fill(/		if (0) mv_fill(/'
mutant "no dark under the picture"           's/		if (y + ch < ah) mv_fill(/		if (0) mv_fill(/'
mutant "the list not by name"                's/qsort(tn, (size_t)nn, sizeof tn\[0\], by_name);/(void)by_name;/'
mutant "a text file in the list"             's/|| !is_pic(de.name, (uint32_t)de.bytes)) continue;/) continue;/'
mutant "End: not the last"                   's/case 0x4D: if (!sh) show(nn - 1); break;/case 0x4D: if (!sh) show(nn - 2); break;/'
mutant "the line: the size of another file"  's/size_text(sz, sizeof sz, sizes\[cur\]);/size_text(sz, sizeof sz, sizes[0]);/'
mutant "no line under the picture"           's/	mv_fill(s, \&(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, 1 }, C_SEP);/	(void)0;/'
mutant "the line not copied to the window"   's/	if (line_s) mv_copy(win, 0, wh - LINE_H, line_s/	if (0) mv_copy(win, 0, wh - LINE_H, line_s/'
mutant "an error: no text"                   's/else if (err == MV_EINVAL) snprintf/else if (0) snprintf/'
mutant "errno: its sign"                     's|L.err = r ? 0 : -\*__mv_errno();|L.err = r ? 0 : *__mv_errno();|'
mutant "the load never stopped"              's/	L.cancel = 1;/	L.cancel = 0;/'
mutant "a shown picture not freed"           's|	if (img) mv_surface_free(img);|	(void)0;|'
mutant "no catalog (English)"                's/l10n_cat = mv_cat_open("view");/l10n_cat = 0;/'
mutant "a relative path refused"               's/	if (p \&\& p\[0\] \&\& p\[0\] != '"'"'\/'"'"' \&\& getcwd(abs, sizeof abs)) {/	if (0) {/'
echo "o7view: $n mutants caught"
