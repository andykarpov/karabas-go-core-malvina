#!/bin/bash
# Н1.2 n1sock: the net task and sockets in the emulator against its ESP8266 model and servers on this PC
# (servers.py), twice: as the module answers, and with "busy p..." on every 5th command (--esp-faults 1); then the
# same test against broken os sources (each must fail). Seconds (the mutants: a minute).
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
read -r _ PE PS PK PU PV < "$T/ports"
PN=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')   # nobody listens
printf '%s %s %s %s %s %s\n' "$PE" "$PS" "$PK" "$PU" "$PN" "$PV" > "$T/ports.txt"
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = .mvx, $2 = faults: "N1SOCK END 0 WRONG", no WRONG line, the kernel halts, no panic
	cp "$B/disk.img" "$T/disk.img"
	if [ "$2" = 2 ]; then sed 's/$/ 1/' "$T/ports.txt" > "$T/ports2.txt"; else cp "$T/ports.txt" "$T/ports2.txt"; fi
	mcopy -i "$T/disk.img" "$T/ports2.txt" ::ports.txt
	date +%s > "$T/now.txt"
	mcopy -i "$T/disk.img" "$T/now.txt" ::now.txt
	timeout "${N1_TIMEOUT:-60}" "$EMU" --load "$1" --disk "$T/disk.img" --frames 3000 --quiet --debug-fifo 8 \
		--esp-faults "$2" --esp-log "$B/at$2.log" > "$B/out$2.txt" 2>&1 || true
	local o=$B/out$2.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" && [ "$(grep -c '^N1SOCK END' "$o")" = 1 ] \
		&& grep -qx 'N1SOCK END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
for f in 0 1 2; do
	passes "$B/n1sock.mvx" $f || { grep -v ' ok$' "$B/out$f.txt" | grep -v '^EMU '; echo "n1sock: FAILED (faults $f)"; exit 1; }
	echo "n1sock: $(grep -c ' ok$' "$B/out$f.txt") checks ok (faults $f: $(grep -c . "$B/at$f.log") AT lines)"
done

[ -n "$N1_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = source under os/, $3 = sed script on it, $4 = --esp-faults (0)
	local src=$OS/$2 base=$(basename "$2") obj
	obj=${base%.*}.o
	mut_gate "$src" || return 0
	sed "$3" "$src" > "$T/$base"
	cmp -s "$src" "$T/$base" && { echo "n1sock: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc -I"$(dirname "$src")" $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/$obj" "$T/$base"
	local objs="" o found=0
	for o in $OBJS; do
		if [ "$(basename "$o")" = "$obj" ]; then objs="$objs $T/$obj"; found=1; else objs="$objs $o"; fi
	done
	[ $found = 1 ] || { echo "n1sock: mutation '$1': no $obj in the image"; exit 1; }
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if N1_TIMEOUT=20 passes "$T/m.mvx" "${4:-0}"; then echo "n1sock: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
# (IRQ NET left in the mask: equivalent - the interrupt is a byte's, not a level: the mask only saves interrupts)
mutant "IRQ NET: the task not signalled"         kernel/drv.c 's/if (t) k_signal_task(t, K_PUB->net_mask);/(void)0;/'
mutant "more asked of the module than fits"      net/net.c 's/if (!s->gone \&\& n > room) n = room;/(void)0;/'
mutant "a link ends before its bytes are read"   net/net.c 's/if (l \&\& l->closed \&\& !l->avail \&\& s->state != K_SK_DOWN/if (l \&\& l->closed \&\& s->state != K_SK_DOWN/'
mutant "no interrupt stirs the entropy pool"   kernel/task.c 's/p->pool\[i\] = ((x << 7 | x >> 25) ^ t0 ^ (uint32_t)st << 16) + p->pool\[(i + 5) \& 7\];/(void)x;/'
mutant "SNTP time: the month one off"         net/net.c 's/int32_t yy = m < 2 ? y - 1 : y, mm = m + 1;/int32_t yy = m < 2 ? y - 1 : y, mm = m + 2;/'
mutant "DNS: no cache"                           net/net.c 's/{ \*ip = dns\[i\].ip; hit = 1; }/{ (void)0; }/'
mutant "DNS: the case of a name matters"         net/net.c 's/char x = \*a >= .A. \&\& \*a <= .Z. ? (char)(\*a + 32) : \*a, y = \*b >= .A. \&\& \*b <= .Z. ? (char)(\*b + 32) : \*b;/char x = *a, y = *b;/'
mutant "a sixth link let through"                net/net.c 's/if (busy >= NLINK) r = MV_ENFILE;/(void)0;/'
mutant "close drops what was written"           net/net.c 's/if (s->gone \&\& !l->closed \&\& !(out \&\& s->state == K_SK_OPEN)) {/if (s->gone \&\& !l->closed) {/'
mutant "a silent module probed for ever"         net/net.c 's/static void up_end(void) { N.up_again = 0; N.timeouts = 0;/static void up_end(void) {/' 2
# (a refused link given again at once: not seen here - the model sends "ERROR" and "<id>,CLOSED" in one burst, both
#  parsed before the next command; the hold is for a module whose CLOSED comes later)
mutant "a closed socket's link kept"             net/net.c 's/if (s->gone \&\& !l->closed \&\& !(out \&\& s->state == K_SK_OPEN)) {/if (0) {/'
mutant "active receive (no CIPRECVMODE)"         net/net.c 's/sync("AT+CIPRECVMODE=1", 1000000);/(void)0;/'
mutant "the TX FIFO overfilled"                  net/net.c 's/uint32_t room = 256u - NET_TX_COUNT;/uint32_t room = 256u;/'
mutant "a busy request not asked again"          net/net.c 's/if (N.busy) { N.req->state = Q_QUEUED; break; }/(void)0;/' 1
mutant "a request's address overwritten"         net/net.c 's/r->got = 0; tx_s("AT+PING=/r->ip = 0; tx_s("AT+PING=/' 1
mutant "no socket closed: never gone"            exec/stream.c 's/if (!s->ends) { s->gone = 1; __mv_net_kick(); }/(void)0;/'
mutant "dup does not count a socket's end"       exec/stream.c 's/if (e->obj >= SOCK0) sk(e->obj)->ends++;/if (e->obj >= SOCK0) (void)0;/'
mutant "a child adopts a socket as a terminal"   exec/stream.c 's/if (obj >= SOCK0) return sock_adopt(proc, i, obj, gen);/(void)0;/'
mutant "UDP: the rest of a datagram kept"        exec/stream.c 's/skip = 2 + len - k;/skip = 2;/'
mutant "a socket's read never non-blocking"      exec/stream.c 's/if (nb) { mv_permit(); return MV_EAGAIN; }/(void)0;/'
mutant "a socket's ring never freed"             exec/stream.c 's/if (s->buf) mv_free(s->buf);/(void)0;/'
echo "n1sock: $n mutations of the net caught"
