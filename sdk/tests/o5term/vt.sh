#!/bin/bash
# О5.3 o5term: apps/term/vt.c on the host (tests/o5term/vthost.c), then the same against broken copies of vt.c.
#   vt.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
B=$1
HERE=$(cd "$(dirname "$0")" && pwd)
VT=$HERE/../../apps/term
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir -p "$B"
gcc -O1 -Wall -Wextra -Werror -I"$VT" -o "$B/vthost" "$HERE/vthost.c" "$VT/vt.c"
"$B/vthost" > "$B/vthost.txt" || { cat "$B/vthost.txt"; echo "vt: FAILED"; exit 1; }
sed 's/^vthost: \([0-9]*\) checks.*/vt: \1 checks ok (host)/' "$B/vthost.txt"
n=0
mutant() {   # $1 = what, $2 = sed script on vt.c
	mut_gate "$VT/vt.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$VT/vt.c" > "$T/vt.c"
	cmp -s "$VT/vt.c" "$T/vt.c" && { echo "vt: mutation '$1' changed nothing"; exit 1; }
	cp "$VT/vt.h" "$T/"
	gcc -O1 -w -I"$T" -o "$T/m" "$HERE/vthost.c" "$T/vt.c"
	if timeout 10 "$T/m" > /dev/null; then echo "vt: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no deferred wrap"                 's/^\telse v->wrap = 1;/\telse { v->cx = 0; lf(v); }/'
mutant "the region ignored by LF"         's/if (v->cy == v->sb) up(v, v->st, v->sb, 1);/if (v->cy == v->rows - 1) up(v, 0, v->rows - 1, 1);/'
mutant "no history"                       's/if (v->hist < v->nl - VT_MAXR) v->hist++;/(void)0;/'
mutant "dirty marks not moved by a scroll" 's/memmove(v->dirty, v->dirty + n, (size_t)(v->rows - n));/(void)0;/'
mutant "CUP: rows and columns swapped"    "s/go(v, p(v, 1, 1) - 1, p(v, 0, 1) - 1);/go(v, p(v, 0, 1) - 1, p(v, 1, 1) - 1);/"
mutant "a parameter 0 not the default"    's/return i < v->np \&\& v->par\[i\] > 0 ? v->par\[i\] : def;/return i < v->np \&\& v->par[i] >= 0 ? v->par[i] : def;/'
mutant "erase with the default background" 's/struct vt_cell b = { 0x20, VT_DEF, v->pen.bg, 0, 0 };/struct vt_cell b = { 0x20, VT_DEF, VT_DEF, 0, 0 };/'
mutant "bright colours as dark"           's/v->pen.fg = (uint8_t)(a - 90 + 8);/v->pen.fg = (uint8_t)(a - 90);/'
mutant "256 colours: the cube wrong"      's/return nearest(lv\[n \/ 36\], lv\[n \/ 6 % 6\], lv\[n % 6\]);/return nearest(lv[n % 6], lv[n \/ 6 % 6], lv[n \/ 36]);/'
mutant "UTF-8: no U+FFFD when cut short"  's/^\t\t\t\tput(v, 0xFFFD);         \/\* cut short/\t\t\t\t(void)0;         \/* cut short/'
mutant "UTF-8: 3 bytes as 2"              's/if (c >= 0xE0 \&\& c <= 0xEF) { v->u = c \& 0x0F; v->need = 2; continue; }/if (c >= 0xE0 \&\& c <= 0xEF) { v->u = c \& 0x0F; v->need = 1; continue; }/'
mutant "DSR: column for row"              's/num(b, \&k, v->cy + 1); b\[k++\] = .;.; num(b, \&k, v->cx + 1);/num(b, \&k, v->cx + 1); b[k++] = 0x3b; num(b, \&k, v->cy + 1);/'
mutant "OSC: no ST end"                   's/case S_OSC_ESC: osc_end(v);/case S_OSC_ESC: v->state = S_OSC;/'
mutant "ICH does not shift"               's/memmove(L + v->cx + n, L + v->cx,/(void)(L + v->cx + n, L + v->cx,/'
mutant "IL at the region bottom"          's/case .L.: if (v->cy >= v->st \&\& v->cy <= v->sb) { down(v, v->cy, v->sb, n); v->cx = 0; } break;/case 0x4c: if (v->cy >= v->st \&\& v->cy <= v->sb) { down(v, v->st, v->sb, n); v->cx = 0; } break;/'
mutant "RI: never scrolls"                's/case .M.: if (v->cy == v->st) down(v, v->st, v->sb, 1); else if (v->cy > 0) v->cy--; break;/case 0x4d: if (v->cy > 0) v->cy--; break;/'
mutant "resize: nothing back from the history" 's/if (k > v->hist) k = v->hist;/k = 0;/'
mutant "alt: the main rows not kept"      's/for (int r = 0; r < v->rows; r++) memcpy(saved(v, r), line(v, r), VT_MAXC \* sizeof(struct vt_cell));/(void)0;/'
mutant "alt: scrolls go to the history"   's/if (a == 0 \&\& b == v->rows - 1 \&\& !v->alt) {/if (a == 0 \&\& b == v->rows - 1) {/'
mutant "alt: the cursor not back"         's/	go(v, v->acx, v->acy);/	(void)0;/'
mutant "alt: on twice saves twice"        's/	if (v->alt) return;\n//;/^static void alt_on/,/^}/{/if (v->alt) return;/d}'
mutant "alt: ? 47 not known"              's/ || v->par\[i\] == 47)/)/'
mutant "alt: resize moves the history"    's/	if (v->alt) {                           \/\* the alternate screen/	if (0) {                           \/* the alternate screen/'
mutant "alt: ESC c keeps it on"           's/	case .c.: alt_off(v); for/	case 0x63: for/'
mutant "tabs every 4"                     's/int x = (v->cx \/ 8 + 1) \* 8;/int x = (v->cx \/ 4 + 1) * 4;/'
mutant "ESC 8 without the pen"            's/case .8.: go(v, v->sx, v->sy); v->pen = v->spen; break;/case 0x38: go(v, v->sx, v->sy); break;/'
mutant "the history overflows"            's/if (b > v->hist) back = v->hist;/(void)0;/; s/if (back > v->hist) back = v->hist;/(void)0;/'
echo "vt: $n mutations of vt.c caught"
