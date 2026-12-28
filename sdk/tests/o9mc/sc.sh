#!/bin/bash
# О9.3 o9sc: Malvina Commander's screen layer and keys (apps/mc/scr.c, keys.c) on the host against the terminal's
# own model (apps/term/vt.c; tests/o9mc/schost.c), then the same against broken copies (each must fail).
# О9.6: the editors' core (apps/common/edcore.c; tests/o9mc/edhost.c: a model, the memory failing) and its mutants.
#   sc.sh <build dir>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
B=$1
HERE=$(cd "$(dirname "$0")" && pwd)
MC=$HERE/../../apps/mc
CO=$HERE/../../apps/common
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
	mut_gate "$MC/$2" || return 0      # О9.8 (tests/mutgate.sh)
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
mutant "dlg: Down stays in the input"      dlg.c 's/ \&\& !(d->ni > 1 \&\& !m \&\& (b == K_UP || b == K_DOWN))//'
mutant "dlg: the password seen"            dlg.c 's/if (r->hide) { h = dots(\&u); u = h; }/(void)h;/'
mutant "dlg: no shadow"                   dlg.c 's/	s->cell\[y\]\[x\].fg = 8; s->cell\[y\]\[x\].bg = 0;/	(void)0;/'
mutant "dlg: Right past the last"         dlg.c 's/if (b == K_RIGHT \&\& on < d->nb - 1) d->focus++;/if (b == K_RIGHT) d->focus++;/'
edbuild() {  # $1 = edcore.c, $2 = the program
	gcc -O1 -w -fsanitize=address,undefined -I"$MC" -I"$CO" -include "$HERE/talloc.h" -c -o "$2.o" "$1" &&
	gcc -O1 -w -fsanitize=address,undefined -I"$MC" -I"$CO" -o "$2" "$HERE/edhost.c" "$2.o"
}
gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$MC" -I"$CO" -include "$HERE/talloc.h" -c -o "$B/edcore.o" "$CO/edcore.c"
gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$MC" -I"$CO" -o "$B/edhost" "$HERE/edhost.c" "$B/edcore.o"
"$B/edhost" > "$B/edhost.txt" 2>&1 || { cat "$B/edhost.txt"; echo "o9sc: editor core FAILED"; exit 1; }
sed -n 's/^o9ed: \([0-9]*\) checks.*/o9sc: editor core: \1 checks ok (host)/p' "$B/edhost.txt"
emutant() {  # $1 = what, $2 = sed script on edcore.c
	mut_gate "$CO/edcore.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$CO/edcore.c" > "$T/edcore.c"
	cmp -s "$CO/edcore.c" "$T/edcore.c" && { echo "o9sc: mutation '$1' changed nothing"; exit 1; }
	edbuild "$T/edcore.c" "$T/e" || { echo "o9sc: mutation '$1' not built"; exit 1; }
	if ASAN_OPTIONS=detect_leaks=1 timeout 10 "$T/e" > /dev/null 2>&1; then echo "o9sc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
emutant "ed: a selection kept after a change" 's/static void unselect(struct ed \*e) { e->ay = -1; e->mark = 0; e->kept = 0; }/static void unselect(struct ed *e) { e->mark = 0; e->kept = 0; }/'
emutant "ed: no memory: not rolled back"      's/	if (!e->oom) { if (e->u != b->u) { drop_list(e->r); e->r = 0; } return; }/	if (1) { if (e->u != b->u) { drop_list(e->r); e->r = 0; } return; }/'
emutant "ed: F6 deletes first"                's/	if (ins_at(e, y, x, t, n)) { free(t); return 1; }/	if (move \&\& c > s2) { int32_t q, w; pos_of(e, s2, \&q, \&w); if (del_range(e, y1, x1, q, w)) { free(t); return 1; } c -= n; move = 0; pos_of(e, c, \&y, \&x); } if (ins_at(e, y, x, t, n)) { free(t); return 1; }/'
emutant "ed: middle lines without their end"  's/ nw\[j\].n = len; nw\[j\].s\[len\] = 0; }/ nw[j].n = len; }/'
emutant "ed: Enter without the indent"        "s/for (int32_t i = 0; i < l->n \&\& i < e->x \&\& (l->s\[i\] == ' ' || l->s\[i\] == '\\\\t') \&\& n < (int32_t)sizeof t; i++) t\[n++\] = l->s\[i\];/(void)l;/"
emutant "ed: Up / Down forget the column"     's/		e->x = ed_x_at(e, y, e->want);/		e->x = ed_x_at(e, y, ed_col(e, e->y, e->x));/'
emutant "ed: a tab as one column"             's/		if (l->s\[i\] == .\\t.) c = (c \/ ED_TAB + 1) \* ED_TAB;/		if (0) c = 0;/'
emutant "ed: BS by bytes"                     's/			if (e->x) del_range(e, e->y, prev_x(e, e->y, e->x), e->y, e->x);/			if (e->x) del_range(e, e->y, e->x - 1, e->y, e->x);/'
emutant "ed: the search not round"            's/	for (int32_t k = 0; k <= e->nl; k++) {/	for (int32_t k = 0; k < e->nl - e->y; k++) {/'
emutant "ed: the search's case not folded"    's/	if (c >= 0x410 \&\& c <= 0x42F) return c + 0x20;/	(void)0;/'
emutant "ed: the kept block typed over"       's/	if (e->kept) unselect(e);               \/\* a kept block/	if (0) unselect(e);               \/* a kept block/'
emutant "ed: F3 a third time: kept"           's/^		if (e->kept) { e->kept = 0; e->ay = -1; }$/		if (0) ;/'
emutant "ed: undo not counted"                's/		e->nu += undo ? -1 : 1;/		(void)0;/'
emutant "ed: the trim cuts a group"           's/ \&\& (i < keep || p->next->gid == p->gid))/ \&\& i < keep)/'
emutant "ed: CRLF saved as LF"                's/if (e->crlf) o\[n++\] = .\\r.;/(void)0;/'
emutant "ed: a word not one undo"             "s/if (!e->typing || ed_sel(e, \&a1, \&b1, \&a2, \&b2) || b == ' ') e->gid++;/e->gid++;/"
gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$MC" -o "$B/vwhost" "$HERE/vwhost.c" "$MC/vw.c" "$MC/scr.c"
"$B/vwhost" > "$B/vwhost.txt" 2>&1 || { cat "$B/vwhost.txt"; echo "o9sc: viewer FAILED"; exit 1; }
sed -n 's/^o9vw: \([0-9]*\) checks.*/o9sc: viewer: \1 checks ok (host)/p' "$B/vwhost.txt"
vmutant() {  # $1 = what, $2 = sed script on vw.c
	mut_gate "$MC/vw.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$MC/vw.c" > "$T/vw.c"
	cmp -s "$MC/vw.c" "$T/vw.c" && { echo "o9sc: mutation '$1' changed nothing"; exit 1; }
	cp "$MC"/*.h "$T/"
	gcc -O1 -w -fsanitize=address,undefined -I"$T" -o "$T/v" "$HERE/vwhost.c" "$T/vw.c" "$MC/scr.c" || { echo "o9sc: mutation '$1' not built"; exit 1; }
	if timeout 20 "$T/v" > /dev/null 2>&1; then echo "o9sc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
vmutant "vw: CRLF's \\r shown"             's/		if (c == .\\r. \&\& byte(v, a + 1) == .\\n.) { a++; continue; }/		(void)0;/'
vmutant "vw: wrapped one column late"     's/		if (v->wrap \&\& col + w > v->w \&\& col > 0) return a;/		if (v->wrap \&\& col + w > v->w + 1 \&\& col > 0) return a;/'
vmutant "vw: a tab as one column"         's/		int32_t w = c == .\\t. ? (col \/ 8 + 1) \* 8 - col : 1;/		int32_t w = 1;/'
vmutant "vw: up: the line's first row"    's/		if (n >= t || n <= r) return r;/		return r;/'
vmutant "vw: down past the end"           's/	for (; k > 0 \&\& b < v->size; k--, done++) {/	for (; k > 0 \&\& v->top < v->size; k--, done++) {/'
vmutant "vw: the line not counted down"   's/		if (v->line > 0 \&\& !v->hex \&\& n > v->top \&\& byte(v, n - 1) == .\\n.) v->line++;/		(void)0;/'
vmutant "vw: the cache: one piece only"   's/		uint64_t c = o - o % (VW_CACHE \/ 2);/		uint64_t c = o - o % VW_CACHE;/'
vmutant "vw: a long line not cut"         's/		if (!v->wrap \&\& a - o >= VW_LMAX) return a;/		(void)0;/'
vmutant "vw: CP1251 as CP866"             's/	if (v->enc == VW_CP1251) { \*cp = CP1251\[b - 128\]; return 1; }/	if (v->enc == VW_CP1251) { *cp = CP866[b - 128]; return 1; }/'
vmutant "vw: the search not folded"       's/	if (c >= 0x410 \&\& c <= 0x42F) return c + 0x20;/	(void)0;/'
vmutant "vw: hex End not aligned"         's/		uint64_t t = v->hex ? (v->size + 15) \& ~(uint64_t)15 : v->size;/		uint64_t t = v->size;/'
vmutant "vw: no bold heading"             "s/	int bold = !v->hex \&\& line_start_at(v, o) \&\& byte(v, o) == '#';/	int bold = 0;/"
vmutant "vw: a read failing loops"        's/v->size = c; return -1; }   \/\* the text ends before/v->size = o; return -1; }   \/* the text ends before/'
gcc -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$MC" -o "$B/menuhost" "$HERE/menuhost.c" "$MC/menu.c" "$MC/scr.c"
"$B/menuhost" > "$B/menuhost.txt" 2>&1 || { cat "$B/menuhost.txt"; echo "o9sc: menus FAILED"; exit 1; }
sed -n 's/^o9mn: \([0-9]*\) checks.*/o9sc: menus: \1 checks ok (host)/p' "$B/menuhost.txt"
mmutant() {  # $1 = what, $2 = sed script on menu.c
	mut_gate "$MC/menu.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$MC/menu.c" > "$T/menu.c"
	cmp -s "$MC/menu.c" "$T/menu.c" && { echo "o9sc: mutation '$1' changed nothing"; exit 1; }
	cp "$MC"/*.h "$T/"
	gcc -O1 -w -fsanitize=address,undefined -I"$T" -o "$T/mm" "$HERE/menuhost.c" "$T/menu.c" "$MC/scr.c" || { echo "o9sc: mutation '$1' not built"; exit 1; }
	if timeout 20 "$T/mm" > /dev/null 2>&1; then echo "o9sc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mmutant "menu: a separator chosen"        's/		if (m->it\[m->open\]\[m->cur\].t) return;/		return;/'
mmutant "menu: past the right edge"       's/	if (x > s->cols - w - 1) x = s->cols - w - 1;/	(void)0;/'
mmutant "menu: Enter keeps it open"       '/	case K_ENTER: {/,/return id;/s/		m->open = -1;/		(void)0;/'
mmutant "menu: no mark"                   's/		if (it\[i\].on) sc_fill(s, x, r, 1, 1, 0x2022, fg, bg);/		(void)0;/'
mmutant "menu: Left not round"            's/menu_open(m, (m->open + m->n - 1) % m->n)/menu_open(m, m->open ? m->open - 1 : 0)/'
mmutant "um: a quote not escaped"         "s/		if (\*s == '\\\\'') {   /		if (0) {   /"
mmutant "um: %s without the selected"     "s/			if (w == 's' \&\& c->ns > 0) {/			if (0) {/"
mmutant "um: an item without commands kept" 's/			if (e \&\& (over || !e->cmd\[0\])) u->n--;   \/\* the one before/			(void)0;   \/* the one before/'
mmutant "um: keys by case"                's/if (lower(u->e\[i\].key) == lower(b))/if (u->e[i].key == b)/'
mmutant "um: commands not joined"         "s/					if (have) e->cmd\[have++\] = '\\\\n';/					(void)0;/"
mmutant "um: not scrolled"                's/	if (u->cur >= u->top + vis) u->top = u->cur - vis + 1;/	(void)0;/'
mmutant "cfg: ftp: no %XX"                 's/		if (c == .%.) {/		if (0) {/'
mmutant "cfg: ftp: the last not first"    's/	for (; k > 0; k--) c->ftp\[k\] = c->ftp\[k - 1\];/	(void)k;/'
mmutant "cfg: a relative path taken"      "s/ \&\& vn < CFG_PATH \&\& \*v == '\/')/ \&\& vn < CFG_PATH)/"
mmutant "cfg: the paths without remember" 's/	if (c->remember \&\& c->path\[0\]\[0\]/	if (c->path[0][0]/'
echo "o9sc: $n mutants caught"
