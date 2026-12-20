#!/bin/bash
# О7.4 o7ui: the ui's slider and the buttons' signs (OS-API 63); 4 frames compared pixel by pixel (o7uicheck.py),
# then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O7UI END 0 WRONG", no WRONG line, the kernel halts, no panic; the frames right
	cp "$O4/font.img" "$T/font.img"
	rm -f -- "$T"/u*_000.png
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/font.img" --frames 2500 --quiet --debug-fifo 8 > "$O4/o7ui_out.txt" 2>&1) || true
	local o=$O4/o7ui_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7UI END' "$o")" = 1 ] \
		&& grep -qx 'O7UI END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/o7uicheck.py" "$T" "$o" "$OS/ui/look.h" "$HERE/../../fonts" > "$O4/o7ui_frame.txt" 2>&1
}

rm -f -- "$O4/o7ui_frame.txt"
passes "$O4/o7ui.mvx" || { grep -v ' ok$' "$O4/o7ui_out.txt" | grep -v '^EMU \|^UI'; cat "$O4/o7ui_frame.txt" 2>/dev/null; for k in 1 2 3 4; do cp "$T/u${k}_000.png" "$O4/o7ui_look$k.png" 2>/dev/null; done; cp "$T"/*_ref.png "$O4/" 2>/dev/null; echo "o7ui: FAILED"; exit 1; }
grep -c ' ok$' "$O4/o7ui_out.txt" | sed 's/^/o7ui: /; s/$/ checks ok/'
for k in 1 2 3 4; do cp "$T/u${k}_000.png" "$O4/o7ui_look$k.png"; done; echo "o7ui: frames to look at: $O4/o7ui_look1.png .. 4"
sed 's/^o7uicheck/o7ui/' "$O4/o7ui_frame.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o7ui: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o7ui: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7ui: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a sign button: the arrow instead"     ui/ui.c 's/tr ? (e->value >= MV_UI_MARK_REW ? M_TR2/0 ? (e->value >= MV_UI_MARK_REW ? M_TR2/'
mutant "« » as play, pause (OS-API 81)"       ui/ui.c 's/M_TR2 + 16 \* (int)(e->value - MV_UI_MARK_REW)/M_TR + 16 * (int)(e->value - MV_UI_MARK_REW)/'
mutant "a value of 14 gets a sign"            ui/ui.c 's/e->value <= MV_UI_MARK_FF,/e->value <= MV_UI_MARK_FF + 1,/'
mutant "a sign: grey, not the text's colour"  ui/ui.c 's/off ? C(UI_OFF) : tr ? (mv_color_t)tc : C(UI_ARROW));/off ? C(UI_OFF) : C(UI_ARROW));/'
mutant "the signs not loaded"                 ui/ui.c 's/for (int k = 0; k < 7; k++) mv_put(u->marks, 0, M_TR/for (int k = 0; k < 0; k++) mv_put(u->marks, 0, M_TR/'
mutant "SLIDER refused by mv_ui_add"          ui/ui.c 's/it->kind > MV_UI_OWN) return MV_EINVAL;/it->kind > MV_UI_PROGRESS) return MV_EINVAL;/'
mutant "SLIDER: min = max accepted"           ui/ui.c 's/if (it->kind == MV_UI_SLIDER \&\& min >= it->max) return MV_EINVAL;/(void)0;/'
mutant "SLIDER: not clamped at the start"     ui/ui.c 's/e->value = it->value < min ? min : it->value > it->max ? it->max : it->value; }/e->value = it->value; }/'
mutant "SLIDER: mv_ui_set not clamped"        ui/ui.c 's/if (e->kind == MV_UI_SLIDER) return v < e->min ? e->min : v > e->max ? e->max : v;/(void)0;/'
mutant "SLIDER: the groove not inset"         ui/ui.c 's/#define SLD_IN 9/#define SLD_IN 7/'
mutant "SLIDER: vertical with min at the top" ui/ui.c 's/g->k = g->vert ? g->b - d : g->a + d;/g->k = g->a + d;/'
mutant "SLIDER: the point's value not rounded" ui/ui.c 's/return e->min + (int32_t)(((int64_t)p \* span + len \/ 2) \/ len);/return e->min + (int32_t)(((int64_t)p * span) \/ len);/'
mutant "SLIDER: no drag"                      ui/ui.c 's/return sld_set(u, e, sld_value(e, ev->x, ev->y), a);/return 0;/'
mutant "SLIDER: the drag kept after the button up" ui/ui.c 's/u->thumb = -1; u->sel_drag = -1; u->slide = -1;/u->thumb = -1; u->sel_drag = -1;/'
mutant "SLIDER: an action for the same value" ui/ui.c '/^static int sld_set/,/^}/s/if (v == e->value) return 0;/(void)0;/'
mutant "SLIDER: the wheel the other way"      ui/ui.c 's/return sld_set(u, e, e->value + ev->dy \* sld_step(e), a);/return sld_set(u, e, e->value - ev->dy * sld_step(e), a);/'
mutant "SLIDER: the wheel works when off"     ui/ui.c 's/if (e->kind == MV_UI_SLIDER \&\& !(e->flags \& MV_UI_OFF)) return sld_set/if (e->kind == MV_UI_SLIDER) return sld_set/'
mutant "SLIDER: a step of 1/10"               ui/ui.c 's/int32_t s = (e->max - e->min) \/ 20;/int32_t s = (e->max - e->min) \/ 10;/'
mutant "SLIDER: Up the other way"             ui/ui.c 's/if (k == K_RIGHT || k == K_UP) return sld_set/if (k == K_RIGHT || k == K_DOWN) return sld_set/'
mutant "SLIDER: no End"                       ui/ui.c 's/if (k == K_END) return sld_set(u, e, e->max, a);/(void)0;/'
mutant "SLIDER: no halo"                      ui/ui.c 's/if (foc) halo(u, g.cx - 7, g.k - 7, 14, 14);/(void)0;/'
mutant "SLIDER: the blue part to the end"     ui/ui.c 's/rect(u, g.a, g.cy - 2, g.k - g.a, 4, off ? C(UI_CHECK_OFF) : C(UI_ACC));/rect(u, g.a, g.cy - 2, g.b - g.a, 4, off ? C(UI_CHECK_OFF) : C(UI_ACC));/'
mutant "SLIDER: off drawn as on"              ui/ui.c 's/mark(u, g.k - 7, g.cy - 7, M_KNOB, 14, off ? C(UI_OFF_BG) : C(UI_WHITE));/mark(u, g.k - 7, g.cy - 7, M_KNOB, 14, C(UI_WHITE));/'
mutant "SLIDER: no ring"                      ui/ui.c 's/mark(u, g.cx - 7, g.k - 7, M_KRING, 14, off ? C(UI_OFF_LINE) : C(UI_KNOB_LINE));/(void)0;/'
mutant "SLIDER: the drag not let go when it is off" ui/ui.c 's/	if (u->slide == i) u->slide = -1;/	(void)0;/'
mutant "SLIDER: min not dumped"               ui/ui.c 's/"UIMIN %d %ld\\n", i, (long)e->min/"UIMIN %d %ld\\n", i, 0L/'
echo "o7ui: $n mutants caught"
