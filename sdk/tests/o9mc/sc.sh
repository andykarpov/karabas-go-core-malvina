#!/bin/bash
# О9.3 o9sc: Malvina Commander's screen layer and keys (apps/mc/scr.c, keys.c) on the host against the terminal's
# own model (apps/term/vt.c; tests/o9mc/schost.c), then the same against broken copies (each must fail).
#   sc.sh <build dir>
set -e
B=$1
HERE=$(cd "$(dirname "$0")" && pwd)
MC=$HERE/../../apps/mc
VT=$HERE/../../apps/term
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
mkdir -p "$B"
gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$MC" -I"$VT" -o "$B/schost" "$HERE/schost.c" "$MC/scr.c" "$MC/keys.c" "$MC/dlg.c" "$VT/vt.c"
"$B/schost" > "$B/schost.txt" 2>&1 || { cat "$B/schost.txt"; echo "o9sc: FAILED"; exit 1; }
grep '^o9sc: cost' "$B/schost.txt"
sed -n 's/^o9sc: \([0-9]*\) checks.*/o9sc: \1 checks ok (host)/p' "$B/schost.txt"
n=0
mutant() {   # $1 = what, $2 = scr.c / keys.c, $3 = sed script
	sed "$3" "$MC/$2" > "$T/$2"
	cmp -s "$MC/$2" "$T/$2" && { echo "o9sc: mutation '$1' changed nothing"; exit 1; }
	cp "$MC"/*.h "$T/"
	local o others=""
	for o in scr.c keys.c dlg.c; do [ "$o" = "$2" ] || others="$others $MC/$o"; done
	gcc -O1 -w -I"$T" -I"$VT" -o "$T/m" "$HERE/schost.c" "$T/$2" $others "$VT/vt.c"
	if timeout 10 "$T/m" > /dev/null 2>&1; then echo "o9sc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "changed cells never sent"         scr.c 's/if (s->valid \&\& same(\&s->cell\[y\]\[x\], \&s->was\[y\]\[x\])) { x++; continue; }/if (s->valid) { x++; continue; }/'
mutant "the old screen not kept"          scr.c 's/			s->was\[y\]\[x\] = s->cell\[y\]\[x\];/			(void)0;/'
mutant "the pen never sent again"         scr.c 's/	if (s->pen.fg != 255 \&\& same_pen(\&s->pen, c)) return;/	if (s->pen.fg != 255) return;/'
mutant "bright colours as dark"           scr.c 's/c->fg < 8 ? 30 + c->fg : 90 + c->fg - 8/c->fg < 8 ? 30 + c->fg : 30 + c->fg - 8/'
mutant "no bold"                          scr.c 's/if (c->attr \& SC_BOLD) { b\[n++\] = .;.; b\[n++\] = .1.; }//'
mutant "the gap over other pens"          scr.c 's/if (!same_pen(\&s->cell\[y\]\[i\], \&s->pen)) ok = 0;/(void)i;/'
mutant "invalidate keeps the old"         scr.c 's/void sc_invalidate(struct scr \*s) { s->valid = 0;/void sc_invalidate(struct scr *s) { s->valid = 1;/'
mutant "CUP: rows and columns swapped"    scr.c 's/n += num(b + n, y + 1); if (x) { b\[n++\] = .;.; n += num(b + n, x + 1); }/n += num(b + n, x + 1); if (y) { b[n++] = 0x3b; n += num(b + n, y + 1); }/'
mutant "the cursor never shown"           scr.c 's/		emit(s, "\\033\[?25h", 6);/		(void)0;/'
mutant "UTF-8: 3 bytes as 2"              scr.c 's/else if (c >= 0xE0 \&\& c <= 0xEF) { c \&= 0x0F; need = 2; }/else if (c >= 0xE0 \&\& c <= 0xEF) { c \&= 0x0F; need = 1; }/'
mutant "keys: modifiers off by one"       keys.c 's/	m--;/	(void)0;/'
mutant "keys: F10 as F9"                  keys.c 's/case 17: case 18: case 19: case 20: case 21: return K_F6 + (uint32_t)(n - 17);/case 17: case 18: case 19: case 20: case 21: return K_F5 + (uint32_t)(n - 17);/'
mutant "keys: ESC alone at once"          keys.c 's/	if (c == 033) { d->st = 1; return; }/	if (c == 033) { put(ctx, K_ESC); return; }/'
mutant "keys: Alt+x as x"                 keys.c 's/if (c >= 0x20 \&\& c < 0x7F) { put(ctx, K_ALT | c); return; }/if (c >= 0x20 \&\& c < 0x7F) { put(ctx, c); return; }/'
mutant "keys: Shift+Tab as Tab"           keys.c "s/if (c == 'Z') { put(ctx, K_TAB | K_SHIFT); return; }/if (c == 'Z') { put(ctx, K_TAB); return; }/"
mutant "keys: the timeout loses ESC"      keys.c 's/	if (d->st == 1) put(ctx, K_ESC);/	if (d->st == 1) (void)0;/'
mutant "keys: SS3 F2 as F1"               keys.c "s/	case 'Q': return K_F2;/	case 'Q': return K_F1;/"
mutant "le: all selected kept on typing"  dlg.c 's/		if (l->all) { l->n = l->c = 0; l->s\[0\] = 0; l->all = 0; }/		l->all = 0;/'
mutant "le: BS by bytes"                  dlg.c 's/else if (l->c) cut(l, prev_(l, l->c), l->c);/else if (l->c) cut(l, l->c - 1, l->c);/'
mutant "le: scrolled, the caret out"      dlg.c 's/	int from = cc > w - 1 ? cc - (w - 1) : 0, k = from;/	int from = 0, k = from;/'
mutant "dlg: Enter in the input: nothing" dlg.c 's/	if (b == K_ENTER \&\& !m) return on >= 0 ? on : d->def;/	if (b == K_ENTER \&\& !m \&\& on >= 0) return on;/'
mutant "dlg: Shift+Tab as Tab"            dlg.c 's/(m \& K_SHIFT ? n - 1 : 1)/(1)/'
mutant "dlg: the check box not ticked"    dlg.c 's/{ d->check = !d->check; return DLG_GOING; }/{ return DLG_GOING; }/'
mutant "dlg: no shadow"                   dlg.c 's/	s->cell\[y\]\[x\].fg = 8; s->cell\[y\]\[x\].bg = 0;/	(void)0;/'
mutant "dlg: Right past the last"         dlg.c 's/if (b == K_RIGHT \&\& on < d->nb - 1) d->focus++;/if (b == K_RIGHT) d->focus++;/'
echo "o9sc: $n mutants caught"
