#!/bin/bash
# Н1.4 n1zifi: the ZiFi32 driver of the net task and mv_net_fetch in the emulator against its ZiFi32 model
# (src/emu/zifi32.c) and servers on this PC (servers.py): as the module answers; with a restart in a stream
# (--zifi-faults 1); without the module; joined by itself: esp32.net in the image, the module joined already, the
# module keeping a network. Then the same test against broken os sources (each must fail). Seconds.
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
python3 -u "$HERE/servers.py" > "$T/ports" &
SRV=$!
for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
read -r _ PH PG < "$T/ports"
printf '%s %s\n' "$PH" "$PG" > "$T/ports.txt"
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = .mvx, $2 = mode: "N1ZIFI END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$B/disk.img" "$T/disk.img"
	mcopy -i "$T/disk.img" "$T/ports.txt" ::ports.txt
	echo "$2" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	local z="--zifi"
	[ "$2" = none ] && z=""
	[ "$2" = restart ] && z="--zifi --zifi-faults 1"
	[ "$2" = kept ] && z="--zifi --zifi-state 1"
	[ "$2" = saved ] && z="--zifi --zifi-state 2"
	[ "$2" = file ] && { printf 'simnet\nsecret\n' > "$T/esp32.net"; mcopy -i "$T/disk.img" "$T/esp32.net" ::System/esp32.net; }
	timeout "${N1_TIMEOUT:-60}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 \
		$z --zifi-log "$B/zifi_$2.log" > "$B/out_$2.txt" 2>&1 || true
	local o=$B/out_$2.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N1ZIFI END' "$o")" = 1 ] \
		&& grep -qx 'N1ZIFI END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
for m in main restart none file kept saved; do
	passes "$B/n1zifi.mvx" $m || { grep -v ' ok$' "$B/out_$m.txt" | grep -v '^EMU '; echo "n1zifi: FAILED ($m)"; exit 1; }
	echo "n1zifi: $m: $(grep -c ' ok$' "$B/out_$m.txt") checks ok ($(grep -c '^ZIFI [0-9A-F]' "$B/zifi_$m.log") commands$(grep -o ' [0-9]* bytes in [0-9]* ms' "$B/out_$m.txt"))"
done

[ -n "$N1_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it, $4 = mode (main)
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "n1zifi: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "n1zifi: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if N1_TIMEOUT=30 passes "$T/m.mvx" "${4:-main}"; then echo "n1zifi: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the URL's padding not sent"              net/net.c 's/for (uint32_t i = n; i \& 3; i++) zx(0);/(void)0;/'
mutant "a fetch ended before its caller ran: MV_EIO" net/net.c 's/s->state == K_SK_OPEN || (s->state == K_SK_DOWN \&\& !s->err) ? 0/s->state == K_SK_OPEN ? 0/'
mutant "a short stream taken as whole"           net/net.c 's/k->total != MV_NET_FETCH_UNKNOWN \&\& k->got < k->total ? MV_ECONNRESET : 0/0/'
mutant "read past the ring"                      net/net.c 's/room >= 512) { z_cmd(Z_READ/room) { z_cmd(Z_READ/'
mutant "a restart not seen"                      net/net.c 's/if (s == 0x7E \&\& Z.op != Z_VER \&\& Z.op != Z_CHECK) { z_restarted(); return; }/(void)0;/' restart
mutant "no join after a restart"                 net/net.c 's/if (Z.have) { z_str(Z_NAME, 0x13, Z.ssid); return; }/(void)0;/; s/^\tZ.tried_saved = 0;$/\t(void)0;/' restart
mutant "esp32.net not read"                      net/net.c 's/if (!Z.tried_file) z_read_file();/(void)0;/' file
mutant "the module's own join not taken"         net/net.c 's/if (ok \&\& v == 2 \&\& !Z.joined \&\& !Z.left)/if (0)/' kept
mutant "the module's network not tried"          net/net.c 's/if (!Z.tried_saved) {/if (0) {/' saved
mutant "the address not waited for"              net/net.c 's/else if (mv_time_us() < Z.ip_until) Z.ip_next/else if (0) Z.ip_next/'
mutant "DATA_S2M after R_END taken as new data"  net/net.c 's/(Z.moved \&\& (s == 0x03 || s == 0x04));/0;/'
mutant "the network not kept"                    net/net.c 's/if (r == 0) z_store(ssid, pwd ? pwd : "");/(void)0;/'
mutant "a gone fetch never freed"                net/net.c 's/if (i == Z.fetch \&\& (Z.stream || Z.arun || Z.ahave)) continue;/continue;/'
mutant "the stream never closed"                 net/net.c 's/if (Z.stream \&\& (gone || Z.ended || !k || !open)) { z_cmd(Z_CLOSE/if (0) { z_cmd(Z_CLOSE/'
mutant "a second fetch let through"              net/net.c 's/if (open) return MV_EBUSY;/(void)0;/; s/if (busy) { mv_permit(); mv_close(fd); return MV_EBUSY; }/(void)0;/'
mutant "the firmware's errors all MV_EIO"        net/net.c 's/case 0xB3: return MV_ENOENT;/(void)0;/'
mutant "the length not given"                    net/net.c 's/if (k) { k->total = z_r32(3);/if (k) { k->total = MV_NET_FETCH_UNKNOWN;/'
mutant "no module: probed for ever"              net/net.c 's/^\tZ.probing = 0;$/\t(void)0;/' none
mutant "a fetch writable"                        exec/stream.c 's/if (s->type == MV_NET_FETCH || s->type == MV_NET_MODULE) { mv_permit(); return MV_EBADF; }/(void)0;/'
echo "n1zifi: $n mutations of the ZiFi32 driver caught"
