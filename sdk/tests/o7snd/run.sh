#!/bin/bash
# О7.1 o7snd: snd on the SND voices (tests/o7snd/sndmain.c); the emulator's SND output (--wav) against sndcheck.py's mix sample by
# sample; then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O7SND END 0 WRONG", no WRONG line, the kernel halts, no panic; the wav right
	# (a blank 1 MB disk for phase D's BLK; tb_soc: no SRAM address moved under /WE)
	rm -f -- "$T/out.wav"
	rm -f -- "$T/disk.img"
	truncate -s 1M "$T/disk.img"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 600 --quiet --debug-fifo 8 --wav "$T/out.wav" > "$O4/o7snd_out.txt" 2>&1) || true
	local o=$O4/o7snd_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|under /WE low' "$o" && [ "$(grep -c '^O7SND END' "$o")" = 1 ] \
		&& grep -qx 'O7SND END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/sndcheck.py" "$T/out.wav" > "$O4/o7snd_wav.txt" 2>&1
}

passes "$O4/o7snd.mvx" || { grep -v ' ok$' "$O4/o7snd_out.txt" | grep -v '^EMU '; cat "$O4/o7snd_wav.txt" 2>/dev/null; cp "$T/out.wav" "$O4/o7snd.wav" 2>/dev/null; echo "o7snd: FAILED"; exit 1; }
grep -c ' ok$' "$O4/o7snd_out.txt" | sed 's/^/o7snd: /; s/$/ checks ok/'
grep '^cost:' "$O4/o7snd_out.txt" | sed 's/^/o7snd: /'
sed 's/^sndcheck/o7snd/' "$O4/o7snd_wav.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o7snd: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o7snd: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7snd: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the step rounded up"               snd/snd.c 's|(uint16_t)(((uint32_t)n->rate << 16) / 48000)|(uint16_t)((((uint32_t)n->rate << 16) + 47999) / 48000)|'
mutant "mono taken as stereo"              snd/snd.c 's/(n->channels == 2 ? SNDV_STEREO : 0)/SNDV_STEREO/'
mutant "U8 taken as S16"                   snd/snd.c 's/(n->format == MV_SND_U8 ? SNDV_U8 : 0)/0/'
mutant "the right volume is the left"      snd/snd.c 's/SNDV_VOLR(v) = vol_now() ? s->vr : 0;/SNDV_VOLR(v) = vol_now() ? s->vl : 0;/'
mutant "master 0 not silent"               snd/snd.c 's/SNDV_VOLL(v) = vol_now() ? s->vl : 0;/SNDV_VOLL(v) = s->vl;/'
mutant "master: VOL = volume"              snd/snd.c 's/SND_VOL = (uint16_t)(vol_now() ? vol_now() - 1 : 0);/SND_VOL = (uint16_t)(vol_now() > 255 ? 255 : vol_now());/'
mutant "unpaused one by one"               snd/snd.c 's/go |= (uint16_t)(1u << v); mv_signal(task, MV_SIG_SND);/SND_VGO = (uint16_t)(1u << v);/'
mutant "paused streams play"               snd/snd.c 's/s->paused = 1; SNDV_CTRL(v) = s->ctrl | SNDV_PAUSE;/s->paused = 1;/'
mutant "close cuts what is queued"         snd/snd.c 's/if (held || !SNDV_AVAIL(v)) { off(s, 0);/if (1) { off(s, 0);/'
mutant "close: a pending unpause ignored"  snd/snd.c 's/int held = s->paused || (go >> v \& 1);/int held = s->paused;/'
mutant "a closed stream never goes"        snd/snd.c 's/if (s->closing) { if (!av) off(s, 1); continue; }/if (s->closing) continue;/'
mutant "a write past the room"             snd/snd.c 's/uint32_t room = s->cap - SNDV_AVAIL(v), k/uint32_t room = s->cap - SNDV_AVAIL(v) + 1, k/'
mutant "no wait for room"                  snd/snd.c 's/if (full) mv_wait(MV_SIG_SND/if (0) mv_wait(MV_SIG_SND/'
mutant "no low_mask"                       snd/snd.c 's/if (s->low_mask) mv_signal(s->task, s->low_mask);/(void)0;/'
mutant "played: AVAIL not taken off"       snd/snd.c 's/uint64_t r = ok(s) ? s->added - SNDV_AVAIL(idx(s)) : 0;/uint64_t r = ok(s) ? s->added : 0;/'
mutant "3 streams"                         snd/snd.c 's/#define NSTREAM SND_VOICES/#define NSTREAM 3/'
mutant "a process's end: voices left on"   kernel/task.c 's/if (t->id == t->process \&\& __mv_snd_proc_end(t->id)) {/if (0) {/'
mutant "no IRQ: low_mask never"            kernel/drv.c 's/if (t) k_signal_task(t, K_PUB->snd_mask);/(void)t;/'
echo "o7snd: $n mutations of snd caught"
