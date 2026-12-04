#!/bin/bash
# О4.3 o4ev: input, focus and events in the emulator (the input given by "EMU KEYS / MOUSE" debug lines),
# then the same test against broken os/wm / kernel sources (each must fail).
#   ev.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O4EV END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$O4/ev.img" "$T/ev.img"
	timeout 120 "$EMU" --load "$1" --disk "$T/ev.img" --frames 3000 --quiet --debug-fifo 8 > "$O4/ev_out.txt" 2>&1 || true
	local o=$O4/ev_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|started while busy' "$o" && [ "$(grep -c '^O4EV END' "$o")" = 1 ] \
		&& grep -qx 'O4EV END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}

passes "$O4/o4ev.mvx" || { grep -v ' ok$' "$O4/ev_out.txt" | grep -v '^EMU '; echo "o4ev: FAILED"; exit 1; }
grep -c ' ok$' "$O4/ev_out.txt" | sed 's/^/o4ev: /; s/$/ checks ok/'
grep '^cost:\|repeats in' "$O4/ev_out.txt" | sed 's/^ */o4ev: /'

n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj
	case "$2" in exec/exec.c) obj=exec_c.o ;; exec/stubs.S) obj=exec_s.o ;; *) obj=${base%.*}.o ;; esac
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o4ev: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o4ev: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o4ev: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "one key per interrupt"             kernel/drv.c 's/^\twhile (KBD_COUNT) {/\tfor (int once = 1; once \&\& KBD_COUNT; once = 0) {/'
mutant "mouse moves not merged"            wm/wm.c 's/if (e->type == MV_EV_MOUSE_MOVE \&\& q->n) {/if (0) {/'
mutant "repeats pile up unread"            wm/wm.c 's/^\tif (unread_key(wins\[focus\].task, rep_key)) return;/\t(void)0;/'
mutant "no repeat"                         wm/wm.c 's/^\tif (k < 0xE0) { rep_key = (uint16_t)k;/\tif (0) { rep_key = (uint16_t)k;/'
mutant "MV_SIG_WINDOW not kept"            wm/wm.c 's/^\t\tif (q->n) mv_signal(self, MV_SIG_WINDOW);/\t\t(void)0;/'
mutant "a click gives no focus"            wm/wm.c 's/{ z_top(u); apply(); set_focus(u); }/{ z_top(u); apply(); }/'
mutant "a click does not raise"            wm/wm.c 's/{ z_top(u); apply(); set_focus(u); }/{ set_focus(u); }/'
mutant "no grab while a button is held"    wm/wm.c 's/^\tint u = grab >= 0 ? grab : win_at(cx, cy);/\tint u = win_at(cx, cy);/'
mutant "no LEAVE / ENTER"                  wm/wm.c 's/^\tif (u >= 0) push(u, MV_EV_ENTER, 0, 0);/\t(void)0;/'
mutant "the focus stays on a dead window"  wm/wm.c '/^static void gone/,/^}/s/^\t\t\tif (w->owner \&\& w->shown \&\& !(w->flags \& MV_WIN_NOFOCUS)) { set_focus(zorder\[k\]); break; }/\t\t\tbreak;/'
mutant "Shift ignored"                     wm/wm.c 's/^\tint sh = (m \& MV_MOD_SHIFT) != 0;/\tint sh = 0;/'
mutant "the pointer not clamped"           wm/wm.c 's/^\t\tif (cx < 0) cx = 0;/\t\t(void)0;/'
mutant "queues of the dead not reused"     wm/wm.c 's/if (!f \&\& (!qs\[k\].task || !__mv_alive(qs\[k\].task))) f = \&qs\[k\];/if (!f \&\& !qs[k].task) f = \&qs[k];/'
mutant "no bound on a queue"               wm/wm.c 's/^\tif (q->n == QLEN) { __mv_wm_lost++; mv_permit(); return; }/\tif (q->n == QLEN) q->n--;/'
echo "o4ev: $n mutations of input / wm caught"
