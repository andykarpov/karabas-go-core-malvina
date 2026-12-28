#!/bin/bash
# О70 o70mod: mv_net_module / _next / _reply (OS-API 104) in the emulator, its loaded module = modsrv.py on this PC; without a
# ZiFi32; without a network. Then the same test against broken os sources (each must fail). Seconds.
#   run.sh <build dir> <disk image> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; IMG=$2; EMU=$3; CROSS=$4; KCFLAGS=$5; LDCMD=$6; OBJS=$7; LIBS=$8
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = .mvx, $2 = mode
	local o=$B/o70mod_$2.txt z="--zifi --zifi-state 2"
	cp "$IMG" "$T/disk.img"
	echo "$2" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	rm -f -- "$T/sock" "$T/ready"
	python3 -u "$HERE/modsrv.py" "$T/sock" "$B/o70mod_srv.txt" > "$T/ready" 2> "$B/o70mod_srv_err.txt" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ready" ] && break; sleep 0.05; done
	[ "$2" = none ] && z=""
	[ "$2" = left ] && z="--zifi --zifi-net nowhere"
	timeout "${O70_TIMEOUT:-60}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 9000 --quiet --debug-fifo 8 \
		$z --zifi-module "$T/sock" --zifi-log "$B/o70mod_$2.log" > "$o" 2>&1 || true
	kill "$SRV"; wait "$SRV" 2>/dev/null || true
	SRV=
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && grep -qx 'O70MOD END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	! grep -q '^zifi:' "$B/o70mod_$2.log" || return 1
	[ "$2" = main ] || return 0
	cmp -s "$HERE/srv.txt" "$B/o70mod_srv.txt" || { diff "$HERE/srv.txt" "$B/o70mod_srv.txt" >> "$o"; return 1; }
}
for m in main none left; do
	passes "$B/o70mod.mvx" $m || { grep -v ' ok$' "$B/o70mod_$m.txt" | grep -v '^EMU ' || true; grep '^zifi:' "$B/o70mod_$m.log" || true; cat "$B/o70mod_srv_err.txt"; echo "o70mod: FAILED ($m)"; exit 1; }
	echo "o70mod: $m: $(grep -c ' ok$' "$B/o70mod_$m.txt") checks ok$(sed -n 's/^O70MOD \([0-9]* KB.s\)$/, \1/p' "$B/o70mod_$m.txt")"
done

n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it
	local src=$OS/$2 base=$(basename "$2") obj objs="" o found=0
	obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "o70mod: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "o70mod: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if O70_TIMEOUT=30 passes "$T/m.mvx" main; then echo "o70mod: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no bytes for an empty answer"        net/net.c 's/else z_wdata((const uint8_t \*)"\\0\\0\\0", 4);/else z_end(0x07);/'
mutant "an orphan left at work"              net/net.c 's/if (ok \&\& (z_r32(3) \& 1)) { M.orphan/if (0) { M.orphan/'
mutant "the network not joined again"        net/net.c 's/M.phase = M_CONN;/M.phase = M_START;/'
mutant "a request unanswered at the close"   net/net.c 's/if (k->mode != K_MQ_NONE) { k->mode = K_MQ_NONE; k->in_len = 0; m_answer(1, 0); return 1; }/(void)0;/; s/M.reask = 1; m_answer(1, 0); break;/break;/'
mutant "deleted while it works"              net/net.c 's/if (!ok || !(z_r32(3) \& 2) || now > M.until) M.phase = M_DEL;/if (1) M.phase = M_DEL;/'
mutant "its own end not seen"                net/net.c 's/if (ok \&\& !(z_r32(3) \& 2)) { M.err = 0; M.phase = M_DEL; }/(void)0;/'
mutant "a fetch beside it"                   net/net.c 's/(o->type != MV_NET_FETCH \&\& o->type != MV_NET_MODULE)/(o->type != MV_NET_FETCH)/; s/(__mv_socks\[i\].type == MV_NET_FETCH || __mv_socks\[i\].type == MV_NET_MODULE)/__mv_socks[i].type == MV_NET_FETCH/'
mutant "the status not sent"                 net/net.c 's/uint8_t a\[5\] = { status };/uint8_t a[5] = { 0 };/'
mutant "the refusal of the firmware lost"    net/net.c 's/if (!ok) { m_fail(s == 0x99 ? MV_ENOMEM : MV_ENOEXEC); break; }/if (!ok) { m_fail(MV_EIO); break; }/'
mutant "read as a stream"                    exec/stream.c 's/|| s->type == MV_NET_PLAY || s->type == MV_NET_MODULE) { mv_permit/|| s->type == MV_NET_PLAY) { mv_permit/'
[ $n = 0 ] || echo "o70mod: $n mutations caught"
