#!/bin/bash
# О25 o25dev: OS-API 93 (tests/o25dev/devmain.c): the pads, the matrix, MIDI in, /dev/usb, the core's reload; what went out
# checked by devcheck.py; the same on an old core; then the same against broken os sources (each must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O4=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
passes() {   # $1 = .mvx: "O25DEV END 0 WRONG", the outputs right, the console silent while /dev/usb is open, the file kept
	rm -f -- "$T/disk.img" "$T"/*.txt
	truncate -s 4M "$T/disk.img"
	mkfs.fat -F 12 "$T/disk.img" > /dev/null
	mmd -i "$T/disk.img" ::System ::System/Settings
	cp "$T/disk.img" "$T/old.img"
	timeout 60 "$EMU" --load "$1" --disk "$T/disk.img" --frames 1500 --quiet --debug-fifo 8 --midi "$T/midi.txt" \
		--midi-pc "$T/pc.txt" --matrix "$T/matrix.txt" > "$O4/o25dev_out.txt" 2>&1 || true
	local o=$O4/o25dev_out.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$\|USBHIDDEN' "$o" && grep -qx 'O25DEV END 0 WRONG' "$o" \
		&& [ "$(tail -1 "$o")" = 'EMU RELOAD' ] && grep -qx 'USBDUP' "$o" && grep -qx 'USBBACK' "$o" \
		&& [ "$(grep '^USBBIG' "$o" | wc -c)" = 1000 ] \
		&& [ "$(mtype -i "$T/disk.img" ::kept.txt)" = kept ] \
		&& python3 "$HERE/devcheck.py" "$T/midi.txt" "$T/pc.txt" "$T/matrix.txt" > "$O4/o25dev_chk.txt" 2>&1
}
passes_old() {
	timeout 60 "$EMU" --old-core --load "$1" --disk "$T/old.img" --frames 400 --quiet --debug-fifo 8 > "$O4/o25dev_old.txt" 2>&1 || true
	! grep -q 'PANIC\|  WRONG$' "$O4/o25dev_old.txt" && grep -q '^old: the reload' "$O4/o25dev_old.txt" \
		&& grep -qx 'O25DEV END 0 WRONG' "$O4/o25dev_old.txt" && grep -qx 'KERNEL HALT 0' "$O4/o25dev_old.txt"
}

passes "$O4/o25dev.mvx" || { grep -v ' ok$' "$O4/o25dev_out.txt" | grep -v '^EMU [JBMS]' | cut -c1-200; cat "$O4/o25dev_chk.txt" 2>/dev/null || true; echo "o25dev: FAILED"; exit 1; }
passes_old "$O4/o25dev.mvx" || { grep -v ' ok$' "$O4/o25dev_old.txt"; echo "o25dev: FAILED on an old core"; exit 1; }
cat "$O4/o25dev_out.txt" "$O4/o25dev_old.txt" | grep -c ' ok$' | sed 's/^/o25dev: /; s/$/ checks ok/'
sed 's/^devcheck/o25dev/' "$O4/o25dev_chk.txt"

[ -n "$O4_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	[ "$2" = exec/exec.c ] && obj=exec_c.o
	mut_gate "$src" || return 0      # О9.8 (tests/mutgate.sh)
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o25dev: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o25dev: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx" && passes_old "$T/m.mvx"; then echo "o25dev: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a pad's change not told"           kernel/drv.c 's/joy_was\[i\] = v;/joy_was[i] = v; continue;/'
mutant "MIDI's enable left on"             kernel/drv.c 's/link_ctrl_off(1);/(void)0;/'
mutant "the console speaks over /dev/usb"  kernel/kdebug.c 's/if (K_PUB->usb_open) {/if (0) {/'
mutant "an old core's FFFF taken"          exec/exec.c 's/int old = (SYS_FEATURES \& 0x8000) != 0;/int old = 0;/'
mutant "the files not written before the reload" exec/proc.c '/^mv_err_t mv_core_reload/,/^}/s/int32_t r = __mv_fs_end(1);/int32_t r = 0;/'
mutant "/dev/usb opened twice"             exec/stream.c 's/int32_t r = usb.ends ? MV_EBUSY :/int32_t r =/'
mutant "/dev/usb: old bytes kept"          exec/stream.c 's/link_ctrl_on(0x200); /(void)0; /'
mutant "/dev/usb: full ignored"            exec/stream.c 's/k < 256 \&\& !(LINK_STATUS \& 2)/k < 2560/'
mutant "/dev/usb: a copy not counted"      exec/stream.c 's/if (e->obj == USB0) usb.ends++;/if (e->obj == USB0) (void)0;/'
mutant "/dev/usb: a dead process keeps it" wm/wm.c 's/^	__mv_stream_gc();/	(void)0;/'
mutant "the matrix of two"                 wm/wm.c 's/if (mtx_owner \&\& mtx_owner != me/if (0/'
mutant "a dead process keeps the matrix"   wm/wm.c 's/mtx_owner = 0; LINK_MTX_CTL = 9; }/(void)0; }/'
mutant "the right half mirrored"           wm/wm.c 's/const uint8_t \*p = px + 16 \* y + 8 \* half;/const uint8_t *p = px + 16 * y + 8 * !half;/'
mutant "the pad's state lost in the event" wm/wm.c 's/if (w.type == MV_EV_JOY) {/if (0) {/'
mutant "the keyboard plays a program's input too" snd/snd.c 's/if (mi_wait) { mv_signal(mi_wait, MV_SIG_SND); mi_wait = 0; }/if (mi_wait) { mv_signal(mi_wait, MV_SIG_SND); mi_wait = 0; } mv_permit(); midi_out(b, n); mv_forbid();/'
mutant "a reader not woken"                snd/snd.c 's/if (mi_wait) { mv_signal(mi_wait, MV_SIG_SND); mi_wait = 0; }/(void)0;/'
mutant "no notes off when taken"           snd/snd.c 's/mi_proc = me; mi_clear(); thru_stop();/mi_proc = me; mi_clear();/'
mutant "no notes off at thru 0"            snd/snd.c 's/if (!th) thru_stop();/(void)0;/'
mutant "thru not kept"                     snd/snd.c 's/thru_on = cfg_get("thru", 1) != 0;/thru_on = 1;/'
mutant "a dead process keeps the input"    snd/snd.c 's/if (mi_proc == proc) {/if (0) {/'
mutant "Active Sensing goes on"            snd/snd.c 's/if (c != 0xFE) mi_deliver/mi_deliver/'
mutant "no running status in"              snd/snd.c 's/if (mi_st >= 0xF0) mi_st = 0;  /mi_st = 0;/'
mutant "a SysEx without its pieces"        snd/snd.c 's/mi_deliver(mi_sx, mi_sxn, 0); mi_sxn = 0;/mi_sxn = 0;/'
mutant "a piece: its rest lost"            snd/snd.c 's/mi_head = h + m; mi_len -= m;/mi_head = h + 2 + len; mi_len -= 2 + len; break;/'
mutant "messages past the room"            snd/snd.c 's/if (k) break; m = n; }/if (k) { mi_head = h + 2 + len; mi_len -= 2 + len; continue; } m = n; }/'
mutant "an old program's size refused"     snd/snd.c 's/#define CFG_OLD offsetof(struct mv_snd_cfg, thru)/#define CFG_OLD sizeof(struct mv_snd_cfg)/'
mutant "the synth gets the PC's"           snd/snd.c 's/if (to \& MV_MIDI_SYNTH) midi_out/if (to) midi_out/'
echo "o25dev: $n mutations of the os caught"
