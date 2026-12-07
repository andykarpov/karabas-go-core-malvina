#!/bin/bash
# О7.1 o7snd: the snd mixer (tests/o7snd/sndmain.c); the emulator's SND output (--wav) against sndcheck.py's mix sample by
# sample; then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT

passes() {   # $1 = .mvx: exactly one "O7SND END 0 WRONG", no WRONG line, the kernel halts, no panic; the wav right
	rm -f -- "$T/out.wav"
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --frames 600 --quiet --debug-fifo 8 --wav "$T/out.wav" > "$O4/o7snd_out.txt" 2>&1) || true
	local o=$O4/o7snd_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7SND END' "$o")" = 1 ] \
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
mutant "no saturation"                     snd/snd.c 's/static int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }/static int32_t clamp16(int32_t v) { return v; }/'
mutant "no interpolation"                  snd/snd.c 's/if (s->frac) {/if (0) {/'
mutant "the next frame at the end too"     snd/snd.c 's/if (s->count > 1) frame_at(s, 1, \&l1, \&r1); else { l1 = l; r1 = r; }/frame_at(s, 1, \&l1, \&r1);/'
mutant "U8 not centred"                    snd/snd.c 's/\*l = ((int32_t)p\[0\] - 128) << 8;/*l = (int32_t)p[0] << 8;/'
mutant "mono: the right channel silent"    snd/snd.c 's/\*r = s->ch == 2 ? (int16_t)(p\[2\] << 8 | p\[3\]) : \*l;/*r = s->ch == 2 ? (int16_t)(p[2] << 8 | p[3]) : 0;/'
mutant "the right volume is the left"      snd/snd.c 's/if (s->vr != 256) r = (r \* (int32_t)s->vr) >> 8;/if (s->vl != 256) r = (r * (int32_t)s->vl) >> 8;/'
mutant "the step rounded up"               snd/snd.c 's|s->step = (uint32_t)(((uint64_t)n->rate << 16) / 48000);|s->step = (uint32_t)((((uint64_t)n->rate << 16) + 47999) / 48000);|'
mutant "master: VOL = volume"              snd/snd.c 's/SND_VOL = (uint16_t)(volume ? volume - 1 : 0);/SND_VOL = (uint16_t)(volume > 255 ? 255 : volume);/'
mutant "close cuts what is queued"         snd/snd.c 's/if (s->count \&\& !s->paused) s->closing = 1;/if (0) s->closing = 1;/'
mutant "paused streams mixed"              snd/snd.c 's/if (!s->paused) mix_stream(s);/mix_stream(s);/'
mutant "a write past the room"             snd/snd.c 's/uint32_t room = s->cap - s->count, k/uint32_t room = s->cap - s->count + 1, k/'
mutant "no wait for room"                  snd/snd.c 's/if (full) mv_wait(MV_SIG_SND/if (0) mv_wait(MV_SIG_SND/'
mutant "no low_mask"                       snd/snd.c 's/if (!s->low) { s->low = 1; struct k_task \*t = k_find(s->task); if (t) k_signal_task(t, s->low_mask); }/(void)0;/'
mutant "9 streams"                         snd/snd.c 's/#define NSTREAM 8/#define NSTREAM 9/'
mutant "played: the FIFO not counted"      snd/snd.c 's/uint64_t queued = s->last > out_pos ? s->last - out_pos : 0;/uint64_t queued = 0;/'
mutant "no IRQ: woken by the timeout only" kernel/drv.c 's/if (t) k_signal_task(t, K_PUB->snd_mask);/(void)t;/'
mutant "never stops"                       snd/snd.c 's/if (playing) { SND_THRESH = 0; SND_CTRL = SND_FLUSH; playing = 0; }/(void)0;/'
echo "o7snd: $n mutations of the mixer caught"
