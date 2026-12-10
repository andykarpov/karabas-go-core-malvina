#!/bin/bash
# О7.2 o7midi: MIDI out and mv_beep (tests/o7midi/midimain.c) on a disk with the test's sounds and sound.cfg; the
# emulator's --midi and --wav checked by midicheck.py; then the same test against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
mkdir -p "$T/snd"
python3 "$HERE/midicheck.py" make "$T/snd"
printf 'midi = 50\nbeep = 1\n' > "$T/sound.cfg"

passes() {   # $1 = .mvx: one "O7MIDI END 0 WRONG", the kernel halts, no panic; MIDI and SND right
	rm -f -- "$T/disk.img" "$T/out.wav" "$T/midi.txt"
	truncate -s 4M "$T/disk.img"
	mkfs.fat -F 12 "$T/disk.img" > /dev/null
	mmd -i "$T/disk.img" ::System ::System/Sounds ::System/Settings
	mcopy -i "$T/disk.img" "$T/snd/info.wav" "$T/snd/warning.wav" "$T/snd/error.wav" ::System/Sounds/
	mcopy -i "$T/disk.img" "$T/sound.cfg" ::System/Settings/
	(cd "$T" && timeout "${O4_TIMEOUT:-120}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 300 --quiet --debug-fifo 8 \
		--wav "$T/out.wav" --midi "$T/midi.txt" > "$O4/o7midi_out.txt" 2>&1) || true
	local o=$O4/o7midi_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^O7MIDI END' "$o")" = 1 ] \
		&& grep -qx 'O7MIDI END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" \
		&& python3 "$HERE/midicheck.py" check "$T/snd" "$T/midi.txt" "$T/out.wav" > "$O4/o7midi_chk.txt" 2>&1
}

passes "$O4/o7midi.mvx" || { grep -v ' ok$' "$O4/o7midi_out.txt" | grep -v '^EMU '; cat "$O4/o7midi_chk.txt" 2>/dev/null; cp "$T/out.wav" "$T/midi.txt" "$O4/" 2>/dev/null; echo "o7midi: FAILED"; exit 1; }
grep -c ' ok$' "$O4/o7midi_out.txt" | sed 's/^/o7midi: /; s/$/ checks ok/'
sed 's/^midicheck/o7midi/' "$O4/o7midi_chk.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o7midi: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o7midi: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o7midi: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no lock: writers mixed"            snd/snd.c 's/mv_err_t e = mv_sem_obtain(K_PUB->midi_sem, MV_FOREVER);/mv_err_t e = 0;/'
mutant "the FIFO's room ignored"           snd/snd.c 's/while ((MIDI_STATUS \& 0x1F) >= 16) mv_sleep_us(1000);/(void)0;/'
mutant "running status refused"            snd/snd.c 's/else if (run) st = run; else return 0;/else return 0;/'
mutant "a short message taken"             snd/snd.c 's/if (i >= n || b\[i\] >= 0x80) return 0;/if (i >= n) break; if (b[i] >= 0x80) return 0;/'
mutant "real time not skipped in a message" snd/snd.c 's/while (i < n \&\& b\[i\] >= 0xF8) i++;/(void)0;/'
mutant "velocity 0 counts as a note on"   snd/snd.c 's/if ((st \& 0xF0) == 0x90 \&\& d\[1\]) \*on/if ((st \& 0xF0) == 0x90) *on/'
mutant "no notes off at a process's end"   snd/snd.c 's/notes_off |= ch;/(void)ch;/'
mutant "the size limit off by one"         snd/snd.c 's/n > 4096 ||/n > 4097 ||/'
mutant "no synth volume at the start"      snd/snd.c 's/int32_t mv = cfg_get("midi", -1);/int32_t mv = -1;/'
mutant "beep = 0 ignored"                  snd/snd.c 's/if (!vol_now() || !cfg_get("beep", 1)) return;/if (!vol_now()) return;/'
mutant "beeps at master 0"                 snd/snd.c 's/if (!vol_now() || !cfg_get("beep", 1)) return;/if (!cfg_get("beep", 1)) return;/'
mutant "a beep not cut by the next"        snd/snd.c 's/if (bcur) beep_stop();/(void)0;/'
mutant "stereo taken as mono"              snd/snd.c 's/r = ch == 2 ? (uint16_t)(p\[2\] | p\[3\] << 8) : l;/r = l;/'
mutant "odd chunks not padded"             snd/snd.c 's/if (len \& 1) len++;/(void)0;/'
mutant "the FIFO fed once"                 snd/snd.c 's/if (bcur) beep_feed();/(void)0;/'
mutant "muted: the synth not silenced"      snd/snd.c 's/uint32_t v = (mute ? 0 : midi_vol) \* 16383u \/ 100u;/uint32_t v = midi_vol * 16383u \/ 100u;/'
mutant "muted: VOL not 0"                   snd/snd.c 's/static uint32_t vol_now(void) { return mute ? 0 : master; }/static uint32_t vol_now(void) { return master; }/'
mutant "the synth sent again unchanged"     snd/snd.c 's/int synth = !midi_sent || c->midi != midi_vol || c->mute != mute;/int synth = 1;/'
mutant "a bad value taken"                  snd/snd.c 's/c->midi > 100 ||/c->midi > 101 ||/'
mutant "sound.cfg not written"              snd/snd.c 's/int32_t fd = mv_open(SOUND_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);/int32_t fd = -1;/'
mutant "the start: master not read"         snd/snd.c 's/int32_t ma = cfg_get("master", 256);/int32_t ma = 256;/'
mutant "the start: icon not read"           snd/snd.c 's/icon_on = cfg_get("icon", 1) != 0;/icon_on = 1;/'
mutant "mv_snd_master: no generation"       snd/snd.c '/^mv_err_t mv_snd_master/,/^}/s/	__mv_snd_gen++;/	(void)0;/'
mutant "no wake for the notes off"         kernel/task.c 's/if (sn) k_signal_task(sn, K_PUB->snd_mask);/(void)sn;/'
echo "o7midi: $n mutations of snd caught"
