#!/bin/bash
# О70.2 o70trace: the command traceroute in the emulator, its module (apps/tracemod/trace.c) built for the PC (host.c: a made up net); trace.elf:
# what the firmware wants of it, and that it is made of that trace.c (when the ESP32's compiler is here). The real net: only on the board.
#   run.sh <build dir> <disk image> <emulator> <traceroute.mvx>
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1 IMG=$2 EMU=$3 CMD=$4
HERE=$(cd "$(dirname "$0")" && pwd)
MOD=$HERE/../../apps/tracemod
T=$(mktemp -d)
SRV=
trap '[ -z "$SRV" ] || kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
r=0
"$MOD/build.sh" "$T/trace.elf" > "$T/build.txt" 2>&1 || r=$?
if [ $r = 0 ]; then
	cmp "$T/trace.elf" "$MOD/trace.elf" || { echo "o70trace: FAILED: trace.elf is not made of this trace.c: apps/tracemod/build.sh apps/tracemod/trace.elf"; exit 1; }
	built="made of trace.c"
elif [ $r = 3 ]; then built="not compared: no ESP32 compiler"
else cat "$T/build.txt"; echo "o70trace: FAILED (trace.elf)"; exit 1; fi
echo "o70trace: $(python3 "$MOD/check.py" "$MOD/trace.elf" | sed 's/^tracemod: //'); $built"
host() { gcc -O1 -g -D_GNU_SOURCE -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -Wno-builtin-declaration-mismatch -DTRACE_C="\"$1\"" -o "$2" "$HERE/host.c"; }
host "$MOD/trace.c" "$T/host" || { echo "o70trace: FAILED (host)"; exit 1; }
passes() {   # $1 = the module's program, $2 = mode
	local o=$B/o70trace_$2.txt z="--zifi --zifi-state 2"
	cp "$IMG" "$T/disk.img"
	echo "$2" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	mmd -D s -i "$T/disk.img" ::System ::System/Bin > /dev/null 2>&1 || true
	mcopy -o -i "$T/disk.img" "$CMD" ::System/Bin/traceroute.mvx
	rm -f -- "$T/sock" "$T/ready"
	"$1" "$T/sock" "$B/o70trace_srv.txt" > "$T/ready" 2> "$B/o70trace_err.txt" &
	SRV=$!
	for i in $(seq 100); do [ -s "$T/ready" ] && break; sleep 0.05; done
	[ "$2" = none ] && z=""
	[ "$2" = left ] && z="--zifi --zifi-net nowhere"
	timeout 60 "$EMU" --load "$B/o70trace.mvx" --disk "$T/disk.img" --frames 90000 --quiet --debug-fifo 8 --esp-net "" \
		$z --zifi-module "$T/sock" --zifi-log "$B/o70trace_$2.log" > "$o" 2>&1 || true
	kill "$SRV" 2>/dev/null; wait "$SRV" 2>/dev/null || true
	SRV=
	! grep -v '^O70TRACE END 0 WRONG$' "$o" | grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\| WRONG$' && grep -qx 'O70TRACE END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o" || return 1
	[ ! -s "$B/o70trace_err.txt" ] && ! grep -q '^zifi:' "$B/o70trace_$2.log" || return 1
	[ "$2" = main ] || return 0
	cmp -s "$HERE/srv.txt" "$B/o70trace_srv.txt" || { diff "$HERE/srv.txt" "$B/o70trace_srv.txt" >> "$o"; return 1; }
}
for m in main none left; do
	passes "$T/host" $m || { grep -v ' ok$' "$B/o70trace_$m.txt" | grep -v '^EMU ' || true; grep '^zifi:' "$B/o70trace_$m.log" || true; head -20 "$B/o70trace_err.txt"; echo "o70trace: FAILED ($m)"; exit 1; }
	echo "o70trace: $m: $(grep -c ' ok$' "$B/o70trace_$m.txt") checks ok"
done
n=0
mutant() {   # of trace.c: $1 = what, $2 = sed script
	mut_gate "$MOD/trace.c" || return 0
	sed "$2" "$MOD/trace.c" > "$T/m.c"
	cmp -s "$MOD/trace.c" "$T/m.c" && { echo "o70trace: mutation '$1' changed nothing"; exit 1; }
	host "$T/m.c" "$T/mhost" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o70trace: mutation '$1' does not build"; exit 1; }
	passes "$T/mhost" main && { echo "o70trace: mutation '$1' NOT caught"; exit 1; }
	n=$((n + 1))
}
mutant "another's answers taken"        's/return (c\[4\] << 8 | c\[5\]) == id ? /return 1 ? /'
mutant "about another address: taken"   's/ || addr_of(i + 16) != to) return -1;/) return -1;/'
mutant "another's echo taken"           's/if (\*from != to) return -1;/(void)0;/'
mutant "a TTL out in pieces taken"      's/type == 11 \&\& code == 0/type == 11/'
mutant "a part of a packet read"        's/if (m < 28 || /if (/; s/ || m < k + 8 / /'
mutant "the checksum"                   's/while (s >> 16) s = (s \& 0xFFFF) + (s >> 16);/s \&= 0xFFFF;/'
mutant "the TTL stays"                  's/IP_TTL_OPT, \&ttl,/IP_TTL_OPT, \&n1,/; s/	uint16_t id = (uint16_t)esp_random();/	uint16_t id = (uint16_t)esp_random(); int n1 = 1;/'
mutant "it goes on after the answer"    's/if (last >= W_THERE) {/if (0) {/'
mutant "a refusal like an answer"       's/last == W_THERE ? E_THERE : E_REFUSED/E_THERE/'
mutant "the stop not heard"             's/{ quit = 1; }/{ quit = 0; }/'
mutant "a request without its number"   's/op, m, n + 1, 20000/op, b, n, 20000/'
mutant "a socket left"                  's/	if (in >= 0) close(in);/	(void)0;/'
[ $n = 0 ] || echo "o70trace: $n mutations caught"
