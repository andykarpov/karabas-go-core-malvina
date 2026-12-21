#!/bin/bash
# О6.2 o6ui: the ui's side list, table, grid in a field, progress bar; 4 frames compared pixel by pixel
# (o6uicheck.py), then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O6UI END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/u*_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 3500 --quiet --debug-fifo 8 > "$O4/o6ui_out.txt" 2>&1) || true
	local o=$O4/o6ui_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O6UI END' "$o")" = 1 ] \
		&& grep -qx 'O6UI END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/o6uicheck.py" "$T" "$o" "$OS/ui/look.h" "$HERE/../../fonts" > "$O4/o6ui_frame.txt" 2>&1
}

rm -f -- "$O4/o6ui_frame.txt"
passes "$O4/o6ui.mvx" || { grep -v ' ok$' "$O4/o6ui_out.txt" | grep -v '^EMU \|^UI'; cat "$O4/o6ui_frame.txt" 2>/dev/null; for k in 1 2 3 4 5 6 7 8 9 10; do cp "$T/u${k}_000.png" "$O4/o6ui_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o6ui: FAILED"; exit 1; }
grep -c ' ok$' "$O4/o6ui_out.txt" | sed 's/^/o6ui: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9 10; do cp "$T/u${k}_000.png" "$O4/o6ui_look$k.png"; done; echo "o6ui: frames to look at: $O4/o6ui_look1.png .. 10"
sed 's/^o6uicheck/o6ui/' "$O4/o6ui_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o6ui: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o6ui: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6ui: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the sort mark not drawn"              ui/ui.c 's/if (srt) mark(u, x0 + cx\[k\] + 14 + tw/if (0) mark(u, x0 + cx[k] + 14 + tw/'
mutant "a right column at its left"           ui/ui.c 's/cell(u, u->r13, right ? rx : lx, yy + (u->sm ? 12 : 15), p, len, rx - lx, right, tc);/cell(u, u->r13, lx, yy + (u->sm ? 12 : 15), p, len, rx - lx, 0, tc);/'
mutant "the 0-wide column gets nothing"       ui/ui.c 's/if (e->ncols \&\& !w) { seen++;/if (0) { seen++;/'
mutant "a title click: no sort action"        ui/ui.c 's/\*r = act(a, i, MV_UI_SORT, k/(void)0; if (0) *r = act(a, i, MV_UI_SORT, k/'
mutant "the sort always up"                   ui/ui.c 's/((e->cols\[k\].flags \& MV_UI_COL_UP) ? 0x100 : 0)/0/'
mutant "the table rows from its top"          ui/ui.c 's/e->y + (e->kind == MV_UI_TABLE ? THEAD(e) : 1)/e->y + 1/'
mutant "no hint when empty"                   ui/ui.c 's/if (!e->nrows \&\& e->hint \&\& e->hint\[0\])/if (0)/'
mutant "a grey side row chosen"               ui/ui.c 's/if (!side_off(e, k) \&\& k != e->value)/if (k != e->value)/'
mutant "the sub line in the text colour"      ui/ui.c 's/on ? C(UI_SIDE_SUB_SEL) : C(UI_OFF));/on ? C(UI_SIDE_SUB_SEL) : C(UI_TEXT));/'
mutant "sub rows as tall as plain ones"       ui/ui.c 's/if (e->rsub \&\& e->rsub\[k\]) return e->sm ? 32 : 40;/(void)0;/'
mutant "the progress not clamped"             ui/ui.c 's/if (e->kind == MV_UI_PROGRESS) return v < 0 ? 0 : v > e->max ? e->max : v;/(void)0;/'
mutant "the progress fill full width"         ui/ui.c 's/(e->w - 4) \* e->value \/ e->max/(e->w - 4)/'
mutant "columns accepted beyond 8"            ui/ui.c 's/(n \&\& !cols) || n > 8)/(n \&\& !cols) || n > 9)/'
mutant "NUMBER: min over max accepted"        ui/ui.c 's/if (it->kind == MV_UI_NUMBER \&\& min > it->max) return MV_EINVAL;/(void)0;/'
mutant "the tooltip at once"                  ui/ui.c 's/#define TIP_US 600000/#define TIP_US 0/'
mutant "a tooltip for a whole name too"       ui/ui.c 's/return ew ? i << 20 | k << 4 : -1;/return i << 20 | k << 4;/'
mutant "MULTI: Ctrl+click only adds"         ui/ui.c 's/mk_put(e, v, !marked(e, v)); e->anchor = v;/mk_put(e, v, 1); e->anchor = v;/'
mutant "MULTI: Shift from the cursor"         ui/ui.c 's/mk_range(e, e->anchor, v); }/mk_range(e, ov >= 0 ? ov : v, v); }/'
mutant "MULTI: Ctrl+arrow moves the set"      ui/ui.c 's/else if (mods \& MV_MOD_CTRL) ;/else if (0) ;/'
mutant "MULTI: the right button resets it"    ui/ui.c 's/if (row < 0 || !marked(e, row)) { mk_range/if (1) { mk_range/'
mutant "MULTI: no action for the set alone"   ui/ui.c 's/if (ov == v \&\& !memcmp(old, e->mk, (uint32_t)nb))/if (ov == v)/'
mutant "MULTI: the cursor dots never"         ui/ui.c 's/return MULTI(e) \&\& r == e->value \&\& !(mk_count(e) == 1/return 0 \&\& !(mk_count(e) == 1/'
mutant "MULTI: mv_ui_set keeps the set"       ui/ui.c 's/if (MULTI(e)) { mk_range(e, v, v); e->anchor = v; }   \/\* OS-API 61 с: only it \*\//(void)0;/'
mutant "MULTI: mv_ui_marked past max"         ui/ui.c 's/if ((uint32_t)n < max) rows\[n\] = r; n++;/if ((uint32_t)n <= max) rows[n] = r; n++;/'
mutant "MULTI: Ctrl+A ignored"                ui/ui.c 's/k == K_SPACE || k == K_A))/k == K_SPACE))/'
mutant "MULTI: Ctrl+Space ignored"            ui/ui.c '0,/else if (k == K_SPACE \&\& (mods \& MV_MOD_CTRL) \&\& MULTI(e)) return sel_to/s//else if (0) return sel_to/'
mutant "MULTI: the grid's Shift+click toggles" ui/ui.c '/^static void grid_click/,/^}/s/mods \& MV_MOD_CTRL ? SEL_TOGGLE : MV_MOD_SHIFT/SEL_TOGGLE/'
mutant "the tooltip kept after a key"         ui/ui.c 's/ev->type != MV_EV_MOUSE_MOVE \&\& ev->type != MV_EV_ENTER) tip_off(u);/0) tip_off(u);/'
mutant "the table's tooltip of its first cell" ui/ui.c 's/if (x >= e->x + 1 + cx\[c\] \&\& x < e->x + 1 + cx\[c + 1\]) {/if (1) {/'
mutant "the tooltip's text cut short"         ui/ui.c 's/if (u->r12) mv_text(s, u->r12, 6, 14, u->tip_s, u->tip_len, C(UI_TIP_TEXT));/if (u->r12) mv_text(s, u->r12, 6, 14, u->tip_s, u->tip_len \/ 2, C(UI_TIP_TEXT));/'
mutant "no mark on a button"                  ui/ui.c 's/			mark(u, lx, e->y + (e->h - 16) \/ 2 + sh, tr ?/			if (0) mark(u, lx, e->y + (e->h - 16) \/ 2 + sh, tr ?/'
mutant "a button's mark: the wrong one"       ui/ui.c 's/M_AR + 16 \* (int)(e->value - 1)/M_AR + 16 * (int)(e->value \& 1)/'
mutant "no tooltip on a button"               ui/ui.c 's/if (!e->hint || !e->hint\[0\]) return -1;/return -1;/'
mutant "the side list not redrawn on the focus" ui/ui.c 's/for (int i = 0; i < u->n; i++) if (u->e\[i\].kind == MV_UI_SIDE \&\& i != u->focus) redraw(u, i);/(void)0;/'
mutant "NUMBER: no zeros to max's digits"    ui/ui.c 's/} while (a || n < d);/} while (a);/'
mutant "NUMBER: not clamped"                  ui/ui.c 's/return v < e->min ? e->min : v > e->max ? e->max : v; }/return v; }/'
mutant "NUMBER: the wheel the other way"      ui/ui.c 's/return num_step(u, e, ev->dy, a);/return num_step(u, e, -ev->dy, a);/'
mutant "NUMBER: no repeat while held"         ui/ui.c 's/if (e->kind == MV_UI_NUMBER) return num_step(u, e, u->ar_pp == 1 ? 1 : -1, a);/if (e->kind == MV_UI_NUMBER) return 0;/'
mutant "NUMBER: any count of digits"          ui/ui.c 's/digs < num_digits(e) \&\&/1 \&\&/'
mutant "NUMBER: PgUp \/ PgDn by 1"             ui/ui.c 's/k == K_PGUP ? 10 : -10/k == K_PGUP ? 1 : -1/'
mutant "NUMBER: the text kept on leaving"     ui/ui.c 's/if (o->kind == MV_UI_NUMBER) num_text(o);/(void)0;/'
mutant "NUMBER: a letter typed"               ui/ui.c "s/(ev->ch >= '0' \&\& ev->ch <= '9' \&\&/(ev->ch >= '0' \&\&/"
mutant "NUMBER: a refused key cuts the selected" ui/ui.c 's/if (!ok) { memcpy(e->text, was, sizeof was); e->cur = wc; e->anchor = wa; return 0; }/if (!ok) { redraw(u, u->focus); return 0; }/'
mutant "NUMBER: no MV_UI_EDIT when typed"     ui/ui.c 's/: act(a, u->focus, MV_UI_EDIT, 0);   \/\* EDIT/: 0;   \/* EDIT/'
mutant "О30 from o6apps: the grid's selection without its frame"  ui/ui.c 's/if (foc) frame(u, xx + 2, yy, g.cw - 4, g.sel, C(UI_ACC_L), 0);/(void)0;/'
mutant "О30 from o6apps: a long name not cut"          ui/ui.c 's/\tif (tw > maxw) {/\tif (0) {/'
mutant "О30 from o6apps: the columns not in the middle" ui/ui.c 's|g->ox = e->x + (p ? 0 : 1) + (room - g->cols \* g->cw) / 2;|g->ox = e->x + (p ? 0 : 1);|'
mutant "О30 from o6apps: not scrolled to the selection" ui/ui.c 's/if (r >= e->top + g.vis) e->top = r - g.vis + 1;/(void)0;/'
mutant "О30 from o6apps: the icons 32 not their own cells" ui/ui.c 's/int big = !e->isz || e->isz >= 48, p/int big = 1, p/'
mutant "О30 from o6apps: down: the next, not the row below" ui/ui.c 's/v = v < 0 ? 0 : v + g.cols < n ? v + g.cols : v;/v = v < 0 ? 0 : v + 1 < n ? v + 1 : v;/'
mutant "О30 from o6apps: a double click not Enter"     ui/ui.c 's/if (k == e->last_row \&\& ms - e->last_ms < DCLICK) {/if (0) {/'
echo "o6ui: $n mutants caught"
