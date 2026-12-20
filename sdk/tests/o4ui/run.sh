#!/bin/bash
# О4.7 o4ui: the ui library (the dialog of the sketch: mouse, keys, the field's editing, tabs, drop-down, resize, alert); 3 frames compared pixel by pixel (uicheck.py), then the same test
# against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4UI END 0 WRONG", no WRONG line, the kernel halts, no panic; the frame right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/u*_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/ui_out.txt" 2>&1) || true
	local o=$O4/ui_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4UI END' "$o")" = 1 ] \
		&& grep -qx 'O4UI END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/uicheck.py" "$T" "$o" "$OS/ui/look.h" "$HERE/../../fonts" > "$O4/ui_frame.txt" 2>&1
}

rm -f -- "$O4/ui_frame.txt"
passes "$O4/o4ui.mvx" || { grep -v ' ok$' "$O4/ui_out.txt" | grep -v '^EMU \|^GLIDE '; cat "$O4/ui_frame.txt"; for k in 1 2 3 4 5 6 7 8 9 10 11; do cp "$T/u${k}_000.png" "$O4/ui_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o4ui: FAILED"; exit 1; }
grep -c ' ok$' "$O4/ui_out.txt" | sed 's/^/o4ui: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9 10 11; do cp "$T/u${k}_000.png" "$O4/ui_look$k.png"; done; echo "o4ui: frames to look at: $O4/ui_look1.png .. 11"
grep '^cost:\|^memory:' "$O4/ui_out.txt" | sed 's/^/o4ui: /'
sed 's/^uicheck/o4ui/' "$O4/ui_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0   # О4.8: the TG68K runs (src/sim/soc/socemu) check the test and the frames only
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4ui: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4ui: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4ui: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a radio group not cleared"                   ui/ui.c 's/if (k != i \&\& u->e\[k\]\.kind == MV_UI_RADIO \&\& u->e\[k\]\.group == e->group \&\& e->group \&\& u->e\[k\]\.value) { u->e\[k\]\.value = 0;/if (k != i \&\& u->e[k].kind == MV_UI_RADIO \&\& u->e[k].group == e->group \&\& e->group \&\& u->e[k].value) { u->e[k].value = 1;/'
mutant "a check box not toggled by the mouse"        ui/ui.c 's/case MV_UI_CHECK: e->value = !e->value;/case MV_UI_CHECK: e->value = e->value;/'
mutant "a button pressed when released outside"      ui/ui.c 's/if (in) return act(a, i, MV_UI_PRESS, 0);/if (1) return act(a, i, MV_UI_PRESS, 0);/'
mutant "a disabled element takes the mouse"          ui/ui.c 's/if (i < 0 || (u->e\[i\]\.flags \& MV_UI_OFF)) return 0;/if (i < 0) return 0;/'
mutant "no double click"                             ui/ui.c 's/#define DCLICK 400/#define DCLICK 0/'
mutant "a disabled element takes the focus"          ui/ui.c 's/ \&\& !(e->flags \& MV_UI_OFF) \&\& shown(u, e);/ \&\& shown(u, e);/'
mutant "a field over its size"                       ui/ui.c 's/if (len + n > e->max) {/if (0) {/'
mutant "no undo"                                     ui/ui.c 's/if (!e->undo) return 0;/return 0;/'
mutant "copied from the text's start"                ui/ui.c 's/r = mv_clip_put(CLIP_T, e->text + a0, (uint32_t)(a1 - a0));/r = mv_clip_put(CLIP_T, e->text, (uint32_t)(a1 - a0));/'
mutant "Enter and Esc swapped"                       ui/ui.c 's/int i = find_flag(u, k == K_ENTER ? MV_UI_DEFAULT : MV_UI_CANCEL);/int i = find_flag(u, k == K_ENTER ? MV_UI_CANCEL : MV_UI_DEFAULT);/'
mutant "the right edge not followed"                 ui/ui.c 's/e->x = e->x0 + ((e->flags \& MV_UI_RIGHT) ? dx : 0);/e->x = e->x0;/'
mutant "a drop-down's answer not taken"              ui/ui.c 's/if (mv_menu_popup(u->win, m, (uint32_t)n, e->x, e->y + e->h) == 0) { u->drop = i; redraw(u, i); }/if (mv_menu_popup(u->win, m, (uint32_t)n, e->x, e->y + e->h) == 0) { redraw(u, i); }/'
mutant "all pages shown"                             ui/ui.c 's/return shown(u, t) \&\& t->value == e->page - 1;/return 1;/'
mutant "the focus halo in the line's colour"         ui/ui.c 's/static void halo(mv_ui_t \*u, int32_t x, int32_t y, int32_t w, int32_t h) { frame(u, x - 2, y - 2, w + 4, h + 4, C(UI_HALO), 1); }/static void halo(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h) { frame(u, x - 2, y - 2, w + 4, h + 4, C(UI_LINE), 1); }/'
mutant "a button's gradient upside down"             ui/ui.c '0,/grad(u, e->x + 1, e->y + 1, e->w - 2, e->h - 2, top, bot);/s//grad(u, e->x + 1, e->y + 1, e->w - 2, e->h - 2, bot, top);/'
mutant "the selection's colour"                      ui/ui.c 's/rect(u, x0, e->y + 4, x1 - x0, 16, C(UI_SEL));/rect(u, x0, e->y + 4, x1 - x0, 16, C(UI_HALO));/'
mutant "an alert's Esc: the first button"            ui/ui.c 's/else if (ev->type == MV_EV_KEY_DOWN \&\& ev->key == K_ESC \&\& !(ev->mods \& (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) b = n - 1;/else if (ev->type == MV_EV_KEY_DOWN \&\& ev->key == K_ESC \&\& !(ev->mods \& (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) b = 0;/'
mutant "the rows' memory kept"                       ui/ui.c 's/^\tif (e->rows) mv_free(e->rows);$/\t(void)0;/'
mutant "the marks' surface kept"                     ui/ui.c 's/if (u->marks) mv_surface_free(u->marks);/(void)0;/'
mutant "a field's text drawn without its shift"      ui/ui.c 's/int32_t tx = e->x + 6 - e->scroll;/int32_t tx = e->x + 6;/'
mutant "the list's thumb not by its rows"            ui/ui.c 's/1, e->top, e->nrows - list_rows(e), list_rows(e), 1 };/1, e->top, e->nrows, list_rows(e), 1 };/'
mutant "a scroll track's page the wrong way"         ui/ui.c 's/\*r = bar_set(u, e, b\.value + (part == 4 ? -b\.pg : b\.pg), a);/*r = bar_set(u, e, b.value + (part == 4 ? b.pg : -b.pg), a);/'
mutant "a thumb not dragged"                         ui/ui.c 's/return bar_set(u, e, thumb_value(e, ev->x, ev->y, u->thumb_d), a);/return 0;/'
mutant "the wheel ignored on a scroll bar"           ui/ui.c 's/return bar_set(u, e, b\.value - ev->dy \* (LISTLIKE(e) ? 3 : b\.pg > 3 ? b\.pg \/ 4 : 1), a);/return 0;/'
mutant "a drop-down left open on MV_EV_MENU 0"       ui/ui.c 's/^\t\t\tu->drop = -1;$/\t\t\t(void)0;/'
mutant "a field's drag not selecting"                ui/ui.c 's/if (c != e->cur) { e->cur = c; field_scroll(u, e); redraw(u, u->sel_drag); }/(void)c;/'
mutant "the bottom edge not followed"                ui/ui.c 's/e->y = e->y0 + ((e->flags \& MV_UI_BOTTOM) ? dy : 0);/e->y = e->y0;/'
mutant "an arrow: no step"                           ui/ui.c 's/\*r = bar_set(u, e, b\.value + (part == 1 ? -b\.step : b\.step), a);/(void)0;/'
mutant "no repeat while held"                        ui/ui.c 's/^\treturn bar_set(u, e, b.value + (u->ar_pp == 1 ? -b.step : b.step), a);$/\treturn 0;/'
mutant "a held arrow repeats off it"                 ui/ui.c 's/if (u->ar_hv != u->ar_pr || u->ar_hp != u->ar_pp) return 0;/(void)0;/'
mutant "an arrow not lit under the pointer"          ui/ui.c 's/if (pr || hv) {                 \/\* flat (B)/if (pr) {                 \/* flat (B)/'
mutant "the arrows' marks swapped"                   ui/ui.c 's/mark(u, ax, ay, M_AR + 16 \* ((b->vert ? 0 : 2) + part - 1), 16, C(UI_ARROW));/mark(u, ax, ay, M_AR + 16 * ((b->vert ? 0 : 2) + 2 - part), 16, C(UI_ARROW));/'
mutant "an alert not a dialog"                 ui/ui.c 's/MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW/MV_WIN_DECOR | MV_WIN_SHADOW/'
mutant "a short bar: a thumb anyway"           ui/ui.c 's/if (room < 16) { \*pos = \*size = 0; return; }/(void)0;/'
mutant "a held arrow kept when hidden"         ui/ui.c 's/^\tif (u->ar_pr == i) u->ar_pr = -1;/\t(void)0;/; s/^\tif (u->ar_hv == i) u->ar_hv = -1;/\t(void)0;/'
mutant "the tick not in the answer"            ui/ui.c 's/if (al->check \&\& mv_ui_get(al->u, al->check) > 0) b |= MV_UI_CHECKED;//'
mutant "no check box"                          ui/ui.c 's/^\tif (check) {  /\tif (0) {  /'
mutant "a shrunk label's tail kept"             ui/ui.c 's/^\t\tif (r1 > r0) {$/\t\tif (0) {/'
mutant "the right button: no context"           ui/ui.c 's/^\t\tif (ev->button == 2) {          \/\* OS-API 61 п \*\//\t\tif (0) {/'
mutant "the right button: the row not selected" ui/ui.c 's/if (row != e->value) { e->value = row; redraw(u, i); }/(void)0;/'
mutant "the context: no x, y"                   ui/ui.c 's/if (a \&\& a->size == sizeof \*a) { a->x = x; a->y = y; }/(void)0;/'
mutant "an older program's act overrun"         ui/ui.c 's/a->size = a->size >= sizeof \*a ? sizeof \*a : 16;/a->size = sizeof *a;/'
mutant "Shift+F10 not the menu"                 ui/ui.c 's/(k == K_F10 \&\& (ev->mods \& MV_MOD_SHIFT))/0/'
mutant "F10 alone the menu"                     ui/ui.c 's/(k == K_F10 \&\& (ev->mods \& MV_MOD_SHIFT))/k == K_F10/'
mutant "the menu key not under the row"         ui/ui.c 's/else if (v >= 0 \&\& v >= e->top \&\& v < e->top + list_rows(e)) y = row0(e) + (v - e->top + 1) \* ROW(e);/else if (0) y = 0;/'
mutant "a password copied (OS-API 78)"            ui/ui.c 's/if (a1 == a0 || (e->flags \& MV_UI_SECRET)) return 0;/if (a1 == a0) return 0;/'
mutant "mv_ui_secret on any element"             ui/ui.c 's/if (!e || e->kind != MV_UI_FIELD) return MV_EINVAL;/if (!e) return MV_EINVAL;/'
mutant "mv_ui_secret: the flag not cleared"      ui/ui.c 's/if (on) e->flags |= MV_UI_SECRET; else e->flags \&= (uint16_t)~MV_UI_SECRET;/e->flags |= MV_UI_SECRET;/'
echo "o4ui: $n mutations of ui caught"
