#!/bin/bash
# О10.3 o10ui: windows from BASIC in the emulator (tests/o10ui/uimain.c): the sketches' programs, frames against ref/
# (check.py; the date from --rtc: DATE$ is in the frames; O10UI_UPDATE=1 O10UI_NO_MUTANTS=1 make o10ui: the references written, after a look), then broken copies of
# os/script/msb_mv.c (the machine's part: mvscript.c and lmv.c are the PC's, tests/o10lang) and of os/wm/wm.c (a program
# names itself, OS-API 84), each must fail. О10.4: the drawing in the frames, the sound (sndcheck.py: the emulator's
# --wav and --midi), mutants of msb_snd.c.
# О11.2: os/script is the library script (in the test kernel's pack): a mutant is a kernel with a broken library.
#   run.sh <build dir> <emulator> <kernel test .mvx> <basic.mvx> <font.img> "<make for a mutant: SCRIPT_SRC=... SCRIPT_OBJ=... SCRIPT_OUT=...>"
#          <cross> "<kernel cflags>" "<ld + flags>" "<the test's objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
O=$1; EMU=$2; TEST=$3; BAS=$4; FONT=$5; MKMUT=$6; CROSS=$7; KCFLAGS=$8; LDCMD=$9; OBJS=${10}; LIBS=${11}
UPDATE=${O10UI_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../os/script/msb_mv.c
SND=$HERE/../../os/script/msb_snd.c
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
passes() {   # $1 = basic.mvx, $2 = the output
	rm -f -- "$T"/*_000.png "$T/snd.wav" "$T/midi.txt"
	"$HERE/mkimg.sh" "$T/disk.img" "$FONT" "$1"
	(cd "$T" && timeout "${O10_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-16 12:00:00" --wav "$T/snd.wav" --midi "$T/midi.txt" --frames 30000 --quiet --debug-fifo 8 > "$2" 2>&1) || true
	! grep -aq 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH\|  WRONG$' "$2" && [ "$(grep -ac '^O10UI END' "$2")" = 1 ] \
		&& grep -aqx 'O10UI END 0 WRONG' "$2" && grep -aqx 'KERNEL HALT 0' "$2" \
		&& python3 "$HERE/check.py" "$2" "$T" "$HERE/ref" $UPDATE > "$O/o10ui_check.txt" 2>&1 \
		&& python3 "$HERE/sndcheck.py" "$T/snd.wav" "$T/midi.txt" >> "$O/o10ui_check.txt" 2>&1
}
o=$O/o10ui_out.txt
if ! passes "$BAS" "$o"; then
	grep -av ' ok$' "$o" | grep -av '^EMU ' | tail -30; cat "$O/o10ui_check.txt" 2>/dev/null || true
	rm -rf -- "${O:?}/o10ui_fail"; mkdir -p "$O/o10ui_fail"; cp "$T"/*.png "$O/o10ui_fail/" 2>/dev/null || true
	echo "o10ui: FAILED (frames: $O/o10ui_fail)"; exit 1
fi
echo "o10ui: $(grep -ac ' ok$' "$o") checks ok"
for k in 0 1 2 3 4 5 6 7 8 9 10 11; do cp "$T/u${k}_000.png" "$O/o10ui_u$k.png"; done
echo "o10ui: frames to look at: $O/o10ui_u0.png .. u11.png"
cp "$T/snd.wav" "$O/o10ui_snd.wav"; echo "o10ui: the sound: $O/o10ui_snd.wav"
grep -a '^cost:' "$o" | sed 's/^/o10ui: /'
sed 's/^o10uicheck/o10ui/' "$O/o10ui_check.txt" | grep -v '^sndcheck: .* ok'

[ -n "$O10UI_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on msb_mv.c ($3: on that file of os/script, О10.4)
	local src=${3:-$SRC} b
	b=$(basename "$src")
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/$b"
	cmp -s "$src" "$T/$b" && { echo "o10ui: mutation '$1' changed nothing"; exit 1; }
	$MKMUT SCRIPT_SRC="$T/$b" SCRIPT_OBJ="${b%.c}.o" SCRIPT_OUT="$T/m" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o10ui: mutation '$1' not built"; exit 1; }
	local keep=$TEST; TEST=$T/m.mvx
	if passes "$BAS" "$T/out.txt"; then TEST=$keep; echo "o10ui: mutation '$1' NOT caught"; exit 1; fi
	TEST=$keep
	# caught by its fault, not by a library that did not load: the first program (sound.bas) ran to its end
	grep -aq '^sound.bas: BEEP, PLAY, PLAY STOP: ended, code 0 .* ok$' "$T/out.txt" || { echo "o10ui: mutation '$1': basic did not run (the library?)"; exit 1; }
	n=$((n + 1))
}
mutant "the program's name never given"      's/^void msb_app_name(const char \*name) { mv_app_name(name); }/void msb_app_name(const char *name) { (void)name; }/'
mutant "a window never shown"                's/		if (!w->shown) { w->shown = 1; mv_win_show(w->w, 2); }/		w->shown = 1;/'
mutant "the close button not told"           's/	case MV_EV_CLOSE: e->type = MSB_CLOSE; e->win = w; return 1;/	case MV_EV_CLOSE: return 1;/'
mutant "Ctrl+C in the wait not seen"         's/	if (r == MV_EINTR) return -1;/	if (r == 12345) return -1;/'
mutant "a dialog gets no events"             's/		if (modal \&\& mv_ui_event(modal->u, \&ev, \&a) == 1) act(e, modal, \&a);/		(void)modal;/'
mutant "new elements never drawn"            's/		mv_ui_draw(w->u);/		;/'
# О10.4: the canvases
mutant "a canvas's drawing never shown"      's/		if (!w->stale) { present(w, 0, w->shown); continue; }/		if (!w->stale) continue;/'
mutant "the canvases not put back on resize" 's/		present(w, 1, 1);               \/\* the canvases over/		; \/\*/'
mutant "a grown canvas loses its picture"    's/	if (c->s) { mv_clip(c->s, 0); mv_copy(n, 0, 0, c->s, 0); mv_surface_free(c->s); }/	if (c->s) mv_surface_free(c->s);/'
mutant "a WIDE canvas not wider"             's/	\*cw = c->w0 + ((c->flags \& MS_WIDE) ? dx : 0);/	*cw = c->w0;/'
mutant "a press at the window's x, y"        's/MSB_MOUSE, w, c->id, 1, (int32_t)ev->button, ev->x - x, ev->y - y,/MSB_MOUSE, w, c->id, 1, (int32_t)ev->button, ev->x, ev->y,/'
mutant "no drag after a press"               's/			if (w->press < 0) { w->press = i; w->button = (int)ev->button; }/			;/'
mutant "the keys never to a canvas"          's/		if (w->keys < 0 || !cv_shown(w, \&w->cv\[w->keys\])) return 0;/		return 0;/'
mutant "a canvas gets no characters"         's/ev->type == MV_EV_CHAR \&\& ev->ch >= 32/ev->type == 99 \&\& ev->ch >= 32/'
mutant "TEXT at its baseline"                's/	mv_text(s, fonts\[px\], x, y + m.ascent,/	mv_text(s, fonts[px], x, y,/'
mutant "SAVEIMAGE an empty picture"          's/	mv_copy(t, 0, 0, c->s, \&(mv_rect_t){ 0, 0, (int16_t)cw, (int16_t)ch });/	;/'
mutant "a tab's canvas not put back"         's/		if (on \&\& !c->was_shown) c->dirty = 1; /		; /'
mutant "BEEP does not wait"                  's/	while (mv_snd_played(s) - p0 < total)/	while (0)/' "$SND"
mutant "a WAV's bytes not swapped"           's/		if (P->W.bits == 16) for/		if (0) for/' "$SND"
mutant "PLAY STOP lets the queue play"       's/	if (P->s) { mv_snd_drop(P->s); mv_snd_close(P->s); P->s = 0; }/	if (P->s) { mv_snd_close(P->s); P->s = 0; }/' "$SND"
mutant "a MIDI cut keeps its notes"          's/	if (P->kind == P_MID) midi_quiet();/	;/' "$SND"
mutant "a MOD never mixed"                   's/		mm_get_audio(\&P->mm, P->mbuf, 1024);/		;/' "$SND"
kmutant() {   # $1 = what, $2 = sed script on os/wm/wm.c: the test kernel built with it
	local src=$HERE/../../os/wm/wm.c objs="" o found=0
	mut_gate "$src" || return 0
	sed "$2" "$src" > "$T/wm.c"
	cmp -s "$src" "$T/wm.c" && { echo "o10ui: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$HERE/../../os/kernel" -c -o "$T/wm.o" "$T/wm.c"
	for o in $OBJS; do
		if [ "$(basename "$o")" = wm.o ]; then objs="$objs $T/wm.o"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o10ui: mutation '$1': no wm.o in the image"; exit 1; }
	$LDCMD -o "$T/k.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/k.elf" "$T/k.mvx" --cross "$CROSS" > /dev/null
	local keep=$TEST; TEST=$T/k.mvx
	if passes "$BAS" "$T/out.txt"; then TEST=$keep; echo "o10ui: mutation '$1' NOT caught"; exit 1; fi
	TEST=$keep
	n=$((n + 1))
}
kmutant "the top bar not drawn again"        '/^static int32_t app_rename/,/^}/{s/^\tbar_dirty = dock_dirty = 1;$/\tdock_dirty = 1;/}'
kmutant "the name cut inside a letter"       's/while (m \&\& ((uint8_t)name\[m\] \& 0xC0) == 0x80) m--; }   \/\* a whole character \*\//}/'
kmutant "the name never reset"               's/	} else if (k >= 0 \&\& onames\[k\].p == p) onames\[k\].p = 0;/	}/'
kmutant "the program's own name not used"    's/		if (onames\[k\].p == p \&\& __mv_alive(p)) { strncpy(out, onames\[k\].name, n - 1);/		if (0) { strncpy(out, onames[k].name, n - 1);/'
echo "o10ui: $n mutants caught"

