#!/bin/bash
# О9.4 o9mc: Malvina Commander in the terminal in the emulator (tests/o9mc/mcmain.c): the checks, the frames against
# ref/ (mccheck.py; O9MC_UPDATE=1 O9MC_NO_MUTANTS=1 make o9mc: written, after a look), then the same with broken
# copies of apps/mc/mc.c and apps/edit/edit.c (each must fail).
#   run.sh <build dir> <emulator> <o5term disk.img> <mc.mvx> "<make for a mutant: MC_SRC=... MC_OUT=...>" <card image>
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O9=$1; EMU=$2; IMG=$3; MC=$4; MKMUT=$5; CARD=$6
UPDATE=${O9MC_UPDATE:+--update}
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/mc
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
FREE=14573568   # bytes of /disk free when the test starts

passes() {   # $1 = mc.mvx, $2 = the output
	cp "$IMG" "$T/disk.img"; cp "$CARD" "$T/sd2a.img"
	mcopy -o -i "$T/disk.img" "$1" ::System/Bin/mc.mvx
	mcopy -o -i "$T/disk.img" "${EDMVX:-$O9/edit.mvx}" ::System/Bin/edit.mvx
	mcopy -o -i "$T/disk.img" "$O9/../o5term/commander.mvx" ::Commander.mvx   # О9.7: the terminal running mc
	# /disk's free space is in the frames: always the same, whatever the programs and catalogs weigh (Б3, О18, О21.7: each
	# put it over a rounding edge). The catalogs of the games, О46, О70 not needed here go; the rest is filled up to FREE
	local c have
	for c in ships durak chess checkers corners gomoku nardy tictac plasma videotex bbs news mesh telega tnfs mail burrow mcode catalog share; do mdel -i "$T/disk.img" "::System/Locale/ru/$c.cat" 2> /dev/null || true; done
	for c in ssh traceroute; do mdel -i "$T/disk.img" "::System/Bin/$c.mvx" 2> /dev/null || true; done
	have=$(mdir -i "$T/disk.img" ::System | grep 'bytes free' | tr -cd 0-9)
	[ "$have" -gt "$FREE" ] || { echo "o9mc: the image is too full: $have bytes free, $FREE needed" >&2; return 1; }
	head -c $((have - FREE)) /dev/zero > "$T/pad.bin"; mcopy -o -i "$T/disk.img" "$T/pad.bin" ::System/pad.bin
	rm -f -- "$T"/m*_000.png "$O9/mc_check.txt"   # its words of this run only
	(cd "$T" && timeout "${O9_TIMEOUT:-180}" "$EMU" --load "$O9/o9mc.mvx" --disk "$T/disk.img" --sd2 none --sd2-alt "$T/sd2a.img" --frames 10000 --quiet --debug-fifo 8 > "$2" 2>&1) || true
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|CRASH' "$2" && [ "$(grep -c '^O9MC END' "$2")" = 1 ] \
		&& grep -qx 'O9MC END 0 WRONG' "$2" && grep -qx 'KERNEL HALT 0' "$2" \
		&& python3 "$HERE/mccheck.py" "$2" "$T" "$HERE/ref" 40 $UPDATE > "$O9/mc_check.txt" 2>&1
}

mkdir -p "$HERE/ref"
if ! passes "$MC" "$O9/mc_out.txt"; then
	grep -v ' ok$' "$O9/mc_out.txt" | grep -v '^EMU ' | tail -30; cat "$O9/mc_check.txt" 2>/dev/null || true
	mkdir -p "$O9/fail"; cp "$T"/m*_000.png "$O9/fail/" 2>/dev/null || true
	echo "o9mc: FAILED (frames: $O9/fail)"; exit 1
fi
grep -c ' ok$' "$O9/mc_out.txt" | sed 's/^/o9mc: /; s/$/ checks ok/'
grep '^cost:\|^memory:' "$O9/mc_out.txt" | sed 's/^/o9mc: /'
for k in $(seq 1 40); do cp "$T/m${k}_000.png" "$O9/mc_m$k.png"; done
echo "o9mc: frames to look at: $O9/mc_m1.png .. mc_m40.png"
sed 's/^mccheck/o9mc/' "$O9/mc_check.txt"

[ -n "$O9MC_NO_MUTANTS" ] && exit 0
[ -n "$UPDATE" ] && { echo "o9mc: the references written: no mutants (they would write theirs)"; exit 0; }
n=0
mutant() {   # $1 = what, $2 = sed script on mc.c
	mut_gate "$SRC/mc.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SRC/mc.c" > "$T/mc.c"
	cmp -s "$SRC/mc.c" "$T/mc.c" && { echo "o9mc: mutation '$1' changed nothing"; exit 1; }
	$MKMUT MC_SRC="$T/mc.c" MC_OUT="$T/m" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o9mc: mutation '$1' not built"; exit 1; }
	if passes "$T/m.mvx" "$T/out.txt"; then echo "o9mc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "Ins selects nothing"              's/strcmp(nm(p, \&p->e\[p->cur\]), "..")) p->e\[p->cur\].sel ^= 1;/strcmp(nm(p, \&p->e[p->cur]), "..")) (void)0;/'
mutant "Tab: the same panel"              's/	case K_TAB: act ^= 1; break;/	case K_TAB: break;/'
mutant "\"..\": the cursor not on the folder" 's/	go_dir(p, to, came\[0\] ? came : 0);/	go_dir(p, to, 0);/'
mutant "folders not first"                's/	if (a->dir != b->dir) return a->dir ? -1 : 1;/	(void)0;/'
mutant "by size: as by name"              's/	else if (SP->sort == 3 \&\& !a->dir) r = /	else if (0) r = /'
mutant "F10: the panels' screen stays"    '/^static void screen_off/,/^}/s/\\033\[?1049l//'
mutant "a new size not seen"              's/if (s \& MV_SIG_WINCH) { tty_size(\&c, \&r); sc_resize(\&S, c, r); if (vv.on) vw_size(\&V, c, r - 2); dirty = 1; }/(void)s;/'
mutant "cd: to the shell"                 's/if (!strncmp(s, "cd", 2) \&\& (s\[2\] == . . || !s\[2\])) {/if (0) {/'
mutant "the command not in the panel's folder" 's/	run_argv(argv, here(act), s);/	run_argv(argv, 0, s);/'
mutant "End on an empty panel: -1"        's/	case K_END: move(p, p->n); break;/	case K_END: p->cur = p->n - 1; break;/; s/	if (p->cur < 0 || p->cur >= p->n) return;/	if (p->cur >= p->n) return;/; s/if (p->cur >= 0 \&\& p->cur < p->n \&\& strcmp/if (p->cur < p->n \&\& strcmp/'
mutant "Ctrl+H: the hidden stay"          's/	case .h.: hidden = !hidden; load/	case 0x7FFF: hidden = !hidden; load/'
mutant "*: nothing"                       's/if (!m \&\& !cmdl.n \&\& (b == .+. || b == .-. || b == .\*.)) {/if (!m \&\& !cmdl.n \&\& (b == 0x7FFF)) {/'
mutant "the space: into the command line" 's/	if (!m \&\& !cmdl.n \&\& b == . .) b = K_INS;/	(void)0;/'
mutant "the volumes: always the left"     's/	act = vol.side;\n//; s/	go_dir(\&pan\[vol.side\], v.mount, 0);/	go_dir(\&pan[0], v.mount, 0);/'
mutant "Alt+F1: no volumes"               's/	if ((m == K_ALT \&\& (b == K_F1 || b == K_F2)) || (m == K_CTRL \&\& (b == .1. || b == .2.))) { vol_open/	if (0) { vol_open/'
mutant "a medium change not watched"      's/	if ((watch = mv_port_create(0))) mv_volume_watch(watch, WATCH_TYPE);/	(void)0;/'
mutant "F5: the cursor's, not the selected" 's/			if (any ? !e->sel : i != p->cur) continue;/			if (i != p->cur) continue;/'
mutant "F5: always the other panel"       's/	if (t\[0\] == .\/.) snprintf(to, sizeof to, "%s", t);/	if (1) snprintf(to, sizeof to, "%s", pan[!O.side].path);/'
mutant "taken: the box not heard"         's/int32_t r = cp_answer(a == 0 ? CP_REPLACE : CP_SKIP, G.check);/int32_t r = cp_answer(a == 0 ? CP_REPLACE : CP_SKIP, 0);/'
mutant "taken: Skip replaces"             's/cp_answer(a == 0 ? CP_REPLACE : CP_SKIP, G.check)/cp_answer(CP_REPLACE, G.check)/'
mutant "F8 on /ram: to a trash"           's/	if (!good \&\& (ram || in_a_trash(O.dir))) good = 1;/	(void)0;/'
mutant "for good: Enter deletes"          's/T(76, "Cancel"), 0, good);   \/\* for good/T(76, "Cancel"), 0, 0);   \/* for good/'
mutant "the copy not stopped by Esc"      's/	case D_PROG: cp_cancel(); job_end(0); break;/	case D_PROG: dk = D_NONE; break;/'
mutant "F6 of one: no new name"           's/		if (!O.move || O.n != 1) { err_show/		if (1) { err_show/'
mutant "F7: the name not checked"         's/	int32_t r = !name_ok(name) ? MV_EINVAL : /	int32_t r = /'
mutant "the target panel not read again"  's/		load(p, !strcmp(p->path, where) \&\& r >= 0 ? top : 0);/		if (i == O.side) load(p, 0);/'
mutant "F3: no viewer"                    's/	case K_F3: view_ent(); break;/	case K_F3: break;/'
mutant "the view: F3 stays"               "s/	case K_F3: case K_F10: case K_ESC: case 'q': view_close(); return;/	case K_F10: case K_ESC: case 'q': view_close(); return;/"
mutant "the view: F7 finds nothing"       's/vv.exact = G.check; V.hitn = 0; view_find(); }/vv.exact = G.check; V.hitn = 0; }/'
mutant "the view: F6 from the first line" 's/		snprintf(at, sizeof at, "+%lld", (long long)l);/		snprintf(at, sizeof at, "+1");/'
mutant "F4: no editor"                    's/	case K_F4: edit_ent(); break;/	case K_F4: break;/'
mutant "F9: a side's sort on the active"   's/struct panel \*q = \&pan\[(a - A_SORT) \/ 4\];/struct panel *q = \&pan[act];/'
mutant "Ctrl+U: no swap"                  "s/	case 'u': act_do(A_SWAP); return;/	case 'u': return;/"
mutant "F2: %s without the selected"      's/if (p->e\[k\].sel) sel\[ns++\]/if (0) sel[ns++]/'
mutant "Edit the menu: no default written" 's/	if (mv_stat(MC_MENU, \&st) < 0) {/	if (0) {/'
mutant "mc.cfg: written though the same"  's/	if (nb < 0 || (na == nb \&\& !memcmp(a, b, (size_t)nb))) return;/	if (nb < 0) return;/'
mutant "mc.cfg: not read"                 's/	if (n > 0) { b\[n\] = 0; cfg_parse(\&CF, b); }/	(void)n;/'
mutant "mc.cfg: the hidden not kept"      's/	CF.hidden = hidden;/	(void)0;/'
emutant() {  # $1 = what, $2 = sed script on edit.c
	mut_gate "$HERE/../../apps/edit/edit.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$HERE/../../apps/edit/edit.c" > "$T/edit.c"
	cmp -s "$HERE/../../apps/edit/edit.c" "$T/edit.c" && { echo "o9mc: mutation '$1' changed nothing"; exit 1; }
	${MKMUT/mc-mut/edit-mut} ED_SRC="$T/edit.c" ED_OUT="$T/e" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o9mc: mutation '$1' not built"; exit 1; }
	if EDMVX="$T/e.mvx" passes "$MC" "$T/out.txt"; then echo "o9mc: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
emutant "edit: Ctrl+C a break"            's/	tty_set(0);  /	tty_set(MV_TTY_SIGNALS);  /'
emutant "edit: changed, out unasked"      's/	if (!E.changed) { quit = 1; return; }/	{ quit = 1; return; }/'
emutant "edit: Don't save saves"          's/		else if (r == 1) quit = 1;/		else if (r == 1) save_now(1);/'
emutant "edit: Shift+F7 nothing"          's/	case K_F7 | K_SHIFT: if (what\[0\]) find_next(); else ask_find(); return;/	case K_F7 | K_SHIFT: return;/'
echo "o9mc: $n mutants caught"
