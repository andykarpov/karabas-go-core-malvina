#!/bin/bash
# О7.4 o7play: Play.mvx («Проигрыватель») on the fonts' disk in Russian with /disk/Snd of playcheck.py
# (tests/o7play/playmain.c); its sound (--wav) and MIDI out (--midi) checked by playcheck.py, then the same test
# against broken sources of the player (each must fail).
#   run.sh <build dir> <emulator> <kernel test .mvx> <Play.mvx> <play rebuild>
# <play rebuild>: builds Play.mvx from PLAY_SRC=<source> into PLAY_OUT=<path without .mvx> (make play-mut)
# The windows' frames against tests/o7play/ref (O7PLAY_UPDATE=1 O4_NO_MUTANTS=1 make o7play: written, after a look).
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; TEST=$3; APP=$4; REBUILD=$5
UPDATE=${O7PLAY_UPDATE:+--update}       # O7PLAY_UPDATE=1: the frames written as the references (after a look at them)
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1

MM=$SDK/third_party/micromod-20260303
gcc -O2 -w -I"$MM" -o "$T/modref" "$SDK/tests/o7mod/modref.c" "$MM/micromod.c"
python3 "$HERE/playcheck.py" make "$T/snd" "$SDK/tests/o7mod/mkmod.py" "$T/modref"

passes() {   # $1 = Play.mvx: exactly one "O7PLAY END 0 WRONG", the kernel halts, no panic; the sound and the MIDI right
	rm -f -- "$T"/*_000.png "$T/out.wav" "$T/midi.txt" "$O4/play_check.txt"
	cp "$O4/font.img" "$T/disk.img"
	mmd -i "$T/disk.img" ::Programs ::Snd 2>/dev/null || true
	mcopy -i "$T/disk.img" "$1" ::Programs/Play.mvx
	mcopy -i "$T/disk.img" "$T/snd/z.mod" "$T/snd/notes.txt" "$T/snd/e.wav" "$T/snd/d.mid" "$T/snd/c.mod" "$T/snd/b.wav" "$T/snd/a.wav" ::Snd/   # not by name: the player sorts
	(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 \
		--wav "$T/out.wav" --midi "$T/midi.txt" > "$O4/play_out.txt" 2>&1) || true
	local o=$O4/play_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7PLAY END' "$o")" = 1 ] \
		&& grep -qx 'O7PLAY END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/playcheck.py" check "$T/snd" "$T/out.wav" "$T/midi.txt" "$o" > "$O4/play_check.txt" 2>&1 \
		&& python3 "$HERE/playcheck.py" frames "$T" "$o" "$HERE/ref" $UPDATE >> "$O4/play_check.txt" 2>&1
}

passes "$APP" || { grep -v ' ok$' "$O4/play_out.txt" | grep -v '^EMU ' | tail -30; cat "$O4/play_check.txt" 2>/dev/null || true; rm -rf -- "${O4:?}/play_fail"; mkdir -p "$O4/play_fail"; cp "$T"/*.png "$T/out.wav" "$T/midi.txt" "$O4/play_fail/" 2>/dev/null || true; echo "o7play: FAILED (frames, sound: $O4/play_fail)"; exit 1; }
grep -c ' ok$' "$O4/play_out.txt" | sed 's/^/o7play: /; s/$/ checks ok/'
for k in 1 2 3 4 5 6 7 8 9; do cp "$T/p${k}_000.png" "$O4/play_p$k.png"; done
echo "o7play: frames to look at: $O4/play_p1.png .. p9.png"
grep '^cost:' "$O4/play_out.txt" | sed 's/^/o7play: /'
sed 's/^playcheck/o7play/' "$O4/play_check.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on apps/play/play.c: Play.mvx rebuilt
	mut_gate "$SDK/apps/play/play.c" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$2" "$SDK/apps/play/play.c" > "$T/play.c"
	cmp -s "$SDK/apps/play/play.c" "$T/play.c" && { echo "o7play: mutation '$1' changed nothing"; exit 1; }
	$REBUILD PLAY_SRC="$T/play.c" PLAY_OUT="$T/m" > /dev/null 2>&1 || { echo "o7play: mutation '$1' does not build"; exit 1; }
	if passes "$T/m.mvx"; then echo "o7play: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "16 bit: the bytes not turned"         's/if (W.bits == 16) for (int32_t k = 0;/if (0) for (int32_t k = 0;/'
mutant "a chunk of an odd size: no pad"         's/ + (n \& 1)//g'
mutant "24 bit taken"                           's/(b != 8 \&\& b != 16) ||/(b != 8 \&\& b != 16 \&\& b != 24) ||/'
mutant "the window's volume not on the stream"  's/if (vol != 256 \&\& s) mv_snd_volume(s, vol, vol);/(void)0;/'
mutant "MOD seek: mixed from the start"         's/if (f < mixed) { micromod_set_position(0); mixed = 0; }/if (f < mixed) { micromod_set_position(0); mixed = 0; } f = 0;/'
mutant "MOD at 22050 Hz"                        's/		rate = 24000;/		rate = 22050;/'
mutant "MOD levels none"                        's/p->lv\[k\] = (uint8_t)micromod_get_channel_level(k);/p->lv[k] = 0;/'
mutant "velocity not by the volume"             's/uint32_t v = m\[2\] \* vol \/ 256;/uint32_t v = m[2];/'
mutant "a tempo change ignored"                 's/if (!ev\[k\].n) tempo = /if (0) tempo = /'
mutant "the tracks not merged in time"          's/qsort(ev, nev, sizeof \*ev, ev_cmp);/(void)ev_cmp;/'
mutant "running status lost"                    's/			else if (!rs) break;            \/\* data without a status \*\//			else break;/'
mutant "all off: no sustain let go"             's/p\[1\] = 0x40; p\[2\] = 0;/p[1] = 0x41; p[2] = 0;/'
mutant "MIDI levels none"                       's/lvl\[m\[0\] \& 15\] = m\[2\] > lvl/lvl[m[0] \& 15] = 0 > lvl/'
mutant "a text file in the list"                's/|| k == K_NONE || k == K_LIST) continue;/|| k == K_LIST) continue;/'
mutant "→ goes back"                            's/case M_FWD: jump(STEP_MS); break;/case M_FWD: jump(-STEP_MS); break;/'
mutant "stopped: not at 0:00"                   's/{ seek(0); if (kind == K_MOD) mod_info(0, 0); }/{ if (kind == K_MOD) mod_info(0, 0); }/'
mutant "pause: plays on"                        's/} else if (s) mv_snd_pause(s, n != ST_PLAY);/} else if (s) mv_snd_pause(s, n == ST_STOP);/'
mutant "not played: the window stays tall"      's/if (err \&\& !zifi_kind(kind)) set_layout(CH_WAV);/(void)0;/'
mutant "the layout only when MV_EV_RESIZE comes"   's/		if (u) mv_ui_event(u, \&r, \&a);      \/\* the elements follow the bottom \*\//		(void)r; (void)a;/'
mutant "the times right-aligned off by 4"       's/boxed(CW - 45, y, 45, 18, r12, -16, 13, b, C_DIM);/boxed(CW - 45, y, 45, 18, r12, -12, 13, b, C_DIM);/'
mutant "a relative path refused"               's/	if (p \&\& p\[0\] \&\& p\[0\] != '"'"'\/'"'"' \&\& getcwd(abs, sizeof abs)) {/	if (0) {/'
mutant "the off segments black again"         's/mv_fill(lit\[li\], \&(mv_rect_t){ 1, (int16_t)(2 \* MH - 1 - j), (int16_t)(bw - 2), 1 }, dim20(c));/(void)0;/'
mutant "opened at a WAV's height, then taller"   's/	wh = body_h = k0 == K_NONE || k0 == K_WAV ? CH_WAV : CH_BIG;/	wh = body_h = CH_WAV; (void)k0;/'
echo "o7play: $n mutants caught"
