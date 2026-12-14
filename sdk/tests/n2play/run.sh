#!/bin/bash
# Н2.2 n2play: the ZiFi32's sound of the net task (mv_net_play and the rest) in the emulator against its ZiFi32 model
# (src/emu/zifi32.c) and the HTTP server of n1zifi: joined, not joined, without the module, a restart in a fetch.
# The frames the module played of the first stream (--zifi-pcm) = the WAV's, sample for sample; the sound of a run
# before stopped (AUDIO_STOP, TRACK_STOP) before the first of the stream; the modules' objects deleted. Then the same
# against broken os sources (each must fail). Seconds.
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
python3 -u "$HERE/../n1zifi/servers.py" > "$T/ports" &
SRV=$!
for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
read -r _ PH PG < "$T/ports"
printf '%s %s\n' "$PH" "$PG" > "$T/ports.txt"
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = .mvx, $2 = mode: "N2PLAY END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$B/disk.img" "$T/disk.img"
	mcopy -i "$T/disk.img" "$T/ports.txt" ::ports.txt
	echo "$2" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	local z="--zifi --zifi-state 1"
	[ "$2" = none ] && z=""
	[ "$2" = unjoined ] && z="--zifi"
	[ "$2" = restart ] && z="--zifi --zifi-state 1 --zifi-faults 1"
	[ "$2" = old ] && z="--zifi --zifi-state 1 --zifi-faults 2"
	rm -f "$B/pcm_$2.raw"
	timeout "${N2_TIMEOUT:-90}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 \
		$z --zifi-log "$B/zifi_$2.log" --zifi-pcm "$B/pcm_$2.raw" > "$B/out_$2.txt" 2>&1 || true
	local o=$B/out_$2.txt l=$B/zifi_$2.log
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N2PLAY END' "$o")" = 1 ] \
		&& grep -qx 'N2PLAY END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	[ "$2" = none ] && return 0
	# the sound of a run before: AUDIO_STOP, then TRACK_STOP, before the first AUDIO_START
	[ "$2" = old ] || [ "$(grep -m3 -o '^ZIFI \(96\|A2\|90\)$' "$l" | tr '\n' ' ')" = "ZIFI 96 ZIFI A2 ZIFI 90 " ] || { echo "n2play: $2: not stopped first"; return 1; }
	! grep -q 'refused' "$l" || { echo "n2play: $2: $(grep -m1 refused "$l")"; return 1; }
	if [ "$2" = main ]; then
		# the first stream's frames, as the module played them = the WAV's
		cmp -s -n "$(stat -c %s "$B/a.pcm")" "$B/pcm_main.raw" "$B/a.pcm" || { echo "n2play: main: the frames played differ"; return 1; }
		# every module's object deleted (3 made), and the three fetched (Н3.1: read, read in part, read)
		[ "$(grep -c '^ZIFI E0$' "$l")" = 3 ] && [ "$(grep -c '^ZIFI E3$' "$l")" = 6 ] || { echo "n2play: main: objects"; return 1; }
		# Н3.1: the fetches while the sound plays by the asynchronous HTTP (6 started), read by READ_OBJECT
		[ "$(grep -c '^ZIFI 30$' "$l")" = 6 ] && grep -q '^ZIFI E2$' "$l" || { echo "n2play: main: $(grep -c '^ZIFI 30$' "$l") asynchronous fetches, not 6"; return 1; }
	fi
	if [ "$2" = old ]; then   # an older firmware: asked once, then the stream
		[ "$(grep -c '^ZIFI 33$' "$l")" = 1 ] && ! grep -q '^ZIFI 3[012]$' "$l" && grep -q '^ZIFI 26$' "$l" || { echo "n2play: old: not by the stream"; return 1; }
	fi
	return 0
}
for m in main old unjoined none restart; do
	passes "$B/n2play.mvx" $m || { grep -v ' ok$' "$B/out_$m.txt" | grep -v '^EMU '; echo "n2play: FAILED ($m)"; exit 1; }
	echo "n2play: $m: $(grep -c ' ok$' "$B/out_$m.txt") checks ok ($(cat "$B/zifi_$m.log" 2>/dev/null | grep -c '^ZIFI [0-9A-F]') commands)"
done

[ -n "$N2_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it, $4 = mode (main)
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "n2play: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "n2play: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if N2_TIMEOUT=60 passes "$T/m.mvx" "${4:-main}" >/dev/null; then echo "n2play: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "a piece not padded to 4"                 net/net.c 's/left = n, pad = ((n + 3) \& ~3u) - n;/left = n, pad = 0;/'
mutant "the first piece not held to 16 KB"       net/net.c 's/(P.primed || len >= P_FIRST || fin)/(1)/'
mutant "a piece left in the ring"                net/net.c 's/if (ok) { if (pk) p_take(pk, P.n); P.primed = 1; p_state_regs(); }/if (ok) { P.primed = 1; p_state_regs(); }/'
mutant "END before all of it went"               net/net.c 's/if (fin \&\& !len \&\& !P.end_sent)/if (fin \&\& !P.end_sent)/'
mutant "END never sent"                          net/net.c 's/{ z_cmd(Z_PEND, 0x92, 0, 0, 2000000); return 1; }/return 0;/'
mutant "a piece over FREE"                       net/net.c 's/if (len \&\& P.free \&\& (P.primed/if (len \&\& (P.primed/; s/uint32_t n = len < P.free ? len : P.free;/uint32_t n = len;/'
mutant "a seek keeps what was written"           net/net.c '/if (k->mode == MV_PLAY_STREAM) {                \/\* what was written before: not played \*\//,/^\t\t}$/d'
mutant "the state not read"                      net/net.c 's/else z_cmd(Z_PSTATE, 0x97, 0, 0, 2000000);/else return 0;/'
mutant "a module in whole words to its end"      net/net.c 's/if (P.sent + n < size) n \&= ~3u;/n \&= ~3u;/'
mutant "a module loops"                          net/net.c 's/a\[0x3A - 2\] = 1;/a[0x3A - 2] = 0;/'
mutant "a module's format not found"             net/net.c 's/if (!P.fmt) P.fmt = p_sniff(k);/if (!P.fmt) P.fmt = MV_PLAY_MOD;/'
mutant "a module's object not deleted"           net/net.c 's/if (P.started) { P.started = 0; p_handle_cmd(Z_PCLOSE, 0xE3, 2000000); return 1; }/(void)0;/'
mutant "a module not stopped at the close"       net/net.c 's/if (P.inited) { P.inited = 0; z_cmd(Z_PCLOSE, 0xA2, 0, 0, 2000000); return 1; }/P.inited = 0;/'
mutant "TRACK_INIT refused taken as fine"        net/net.c 's/if (!ok) { p_down(MV_ENOEXEC); break; }      \/\* not a module/if (0) { p_down(MV_ENOEXEC); break; }      \/* not a module/'
mutant "paused before: played anyway"            net/net.c 's/if (P.paused) { P.next_state = 0; break; }/(void)0;/'
mutant "the run before not stopped"              net/net.c 's/if (!P.quiet) { z_cmd(Z_PQUIET1, 0x96, 0, 0, 2000000); return; }/P.quiet = 1;/'
mutant "never mixed"                             net/net.c 's/if ((e \& 0x8001) == 0x8000) SND_ESP = 1;/if ((e \& 0x8001) == 0x8000) (void)0;/'
mutant "the spectrum not polled"                 net/net.c 's/if (now < P.vis_until \&\& now >= P.next_vis)/if (0)/'
mutant "the radio's texts not read"              net/net.c 's/(t.flags \& (MV_PLAY_F_URL | MV_PLAY_F_FILE)) == MV_PLAY_F_URL) P.meta_want = 3;/0) P.meta_want = 3;/'
mutant "the meta not cut"                        net/net.c 's/uint32_t k = len < n - 1 ? len : n - 1;/uint32_t k = len;/'
mutant "a fetch before the sound always"         net/net.c 's/if ((P.turn ^= 1) \&\& p_step(now)) return;/(void)0;/'
mutant "a restart not seen by the sound"         net/net.c 's/^\tp_lost(MV_ECONNRESET);$/\t(void)0;/' restart
mutant "a radio without a network started"      net/net.c 's/if (mode >= MV_PLAY_RADIO \&\& !Z.joined) return MV_ENETDOWN;/(void)0;/; s/if (!Z.joined) { p_down(MV_ENETDOWN); return 0; }/(void)0;/' unjoined
mutant "a write after END taken"                 exec/stream.c 's/if (s->fin \&\& s->state != K_SK_DOWN)/if (0)/'
mutant "a module written past its size"          exec/stream.c 's/if (!done \&\& n > s->total - s->got)/if (0)/'
mutant "a play read"                             exec/stream.c 's/if (!s || s->type == MV_NET_PLAY) { mv_permit(); return MV_EBADF; }/if (!s) { mv_permit(); return MV_EBADF; }/'
# Н3.1: the asynchronous HTTP
mutant "a fetch by the stream while the sound plays" net/net.c 's/if (Z.async \&\& !Z.aforce \&\& P.sock >= 0 \&\& Z.url\[0\] == .h.)/if (0)/'
mutant "a fetch asynchronous without the sound"  net/net.c 's/if (Z.async \&\& !Z.aforce \&\& P.sock >= 0 \&\& /if (Z.async \&\& !Z.aforce \&\& /'
mutant "the firmware never asked"                net/net.c 's/if (!Z.ainfo) { Z.ainfo = 1; z_cmd(Z_AINFO, 0x33, 0, 0, 2000000); return; }/Z.ainfo = 1;/'
mutant "an older firmware taken as new"          net/net.c 's/Z.async = ok \&\& v >= 1;/Z.async = 1;/' old
mutant "too big for an object: an error"         net/net.c 's/v\[10\] != 0xB4 \&\& v\[10\] != 0xA0) sock_set/1) sock_set/'
mutant "a fetched object not deleted"            net/net.c 's/z_cmd(Z_ADEL, 0xE3, a, sizeof a, 2000000);/(void)a;/'
mutant "the object's offset not moved"           net/net.c 's/else if ((Z.aoff += Z.an) >= Z.asize/else if ((Z.aoff + Z.an) >= Z.asize/'
mutant "an object's piece over the ring's room"  net/net.c '/^\t\tif (n > room) n = room;$/d'
mutant "the object's length not given"           net/net.c 's/if (want) { k->total = size; k->got = 0;/if (want) { k->got = 0;/'
mutant "the POLL not again"                      net/net.c 's/if (ok \&\& v\[0\] == 1) Z.anext = mv_time_us() + 100000;/if (0) Z.anext = 0;/'
echo "n2play: $n mutants of os sources caught"
