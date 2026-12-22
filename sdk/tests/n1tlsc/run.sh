#!/bin/bash
# Н1.3 n1tlsc: the library tls in the emulator against TLS servers on this PC (tlsserv.py) through its ESP8266:
# tlsprog main (the clock set), clocknet (the clock before roots.ta: the module's time), clockbad (no time at all).
# BearSSL's files checked against their sums first.
# Then tools/mkta.py against python cryptography on the real roots (os/tls/certs), and mutants of os/tls/tls.c (each a
# library built by make into a temporary directory: TLS_C, N1T).
#   run.sh <build dir> <emulator> "<make>"
set -e
. "$(dirname "$0")/../mutgate.sh"
B=$1; EMU=$2; MK=${3:-make}
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$(cd "$HERE/../.." && pwd)
(cd "$HERE/../../third_party/bearssl-7bea48e" && sha256sum --quiet -c SHA256SUMS) || { echo "n1tlsc: BearSSL's files changed"; exit 1; }
T=$(mktemp -d)
SRV=
trap '[ -n "$SRV" ] && kill "$SRV" 2>/dev/null; rm -r -- "${T:?}"' EXIT
python3 -u "$HERE/tlsserv.py" > "$T/ports" &
SRV=$!
for i in $(seq 100); do [ -s "$T/ports" ] && break; sleep 0.05; done
cut -d' ' -f2- "$T/ports" > "$T/ports.txt"
export MTOOLS_SKIP_CHECK=1 TZ=UTC

passes() {   # $1 = build dir, $2 = mode, $3.. = emulator options: TLSPROG <mode> END 0 WRONG, N1TLSC END 0, halted, no panic
	local D=$1 mode=$2; shift 2
	cp "$D/disk.img" "$T/disk.img"
	date +%s > "$T/now.txt"
	mcopy -i "$T/disk.img" "$T/now.txt" ::now.txt
	echo "$mode" > "$T/mode.txt"
	mcopy -i "$T/disk.img" "$T/ports.txt" ::ports.txt
	mcopy -i "$T/disk.img" "$T/mode.txt" ::mode.txt
	timeout "${N1_TIMEOUT:-300}" "$EMU" --load "$D/n1tlsc.mvx" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 \
		--esp-log "$B/at_$mode.log" "$@" > "$B/out_$mode.txt" 2>&1 || true
	local o=$B/out_$mode.txt
	! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\| WRONG:' "$o" && grep -qx "TLSPROG $mode END 0 WRONG" "$o" \
		&& grep -qx 'N1TLSC END 0' "$o" && grep -qx 'KERNEL HALT 0' "$o"
}
run() {
	local s=$SECONDS
	passes "$B" "$@" || { grep -v ' ok$' "$B/out_$1.txt" | grep -v '^EMU '; echo "n1tlsc: FAILED ($1)"; exit 1; }
	echo "n1tlsc: $1: $(grep -c ' ok$' "$B/out_$1.txt") checks ok ($((SECONDS - s)) s; $(grep -h 'handshake .* ms' "$B/out_$1.txt" | tr '\n' ' '))"
}
run main
run clocknet --rtc "2020-01-01 00:00:00"
run clockbad --rtc "2020-01-01 00:00:00" --esp-faults 4
ROOTS=("$SDK"/os/tls/certs/*.pem "$SDK"/os/tls/certs/le/*.pem)
python3 "$SDK/tools/mkta.py" "$T/r.ta" --time 1796256000 "${ROOTS[@]}" > /dev/null 2>&1
python3 "$HERE/tacheck.py" "$T/r.ta" "${ROOTS[@]}" | sed 's/^/n1tlsc: /'

[ -n "$N1_NO_MUTANTS" ] && exit 0
n=0
mutant() {   # $1 = what, $2 = sed script on os/tls/tls.c, $3 = the mode that must fail, $4.. its emulator options
	local what=$1 sc=$2 mode=$3; shift 3
	mut_gate "$SDK/os/tls/tls.c" || return 0
	sed "$sc" "$SDK/os/tls/tls.c" > "$T/tls.c"
	cmp -s "$SDK/os/tls/tls.c" "$T/tls.c" && { echo "n1tlsc: mutation '$what' changed nothing"; exit 1; }
	rm -rf -- "${T:?}/m"
	mkdir -p "$T/m"
	$MK -s -C "$SDK" N1T="$T/m" TLS_C="$T/tls.c" "$T/m/n1tlsc.mvx" "$T/m/disk.img" > "$T/mk.log" 2>&1 || { cat "$T/mk.log"; echo "n1tlsc: mutation '$what' does not build"; exit 1; }
	if MALVINA_EMU_STOP_WRONG=1 N1_TIMEOUT=60 passes "$T/m" "$mode" "$@"; then echo "n1tlsc: mutation '$what' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "no certificate check (any chain)"     's/return w->t->xc.vtable->end_chain(&w->t->xc.vtable);/w->t->xc.vtable->end_chain(\&w->t->xc.vtable); return 0;/' main
mutant "an expired certificate: another reason" 's/if (err == BR_ERR_X509_EXPIRED) return MV_TLS_EXPIRED;//' main
mutant "the clock not checked against roots"  's/if (now < built) {/if (0) {/' clocknet --rtc "2020-01-01 00:00:00"
mutant "every session resumed (reported)"     's/t->resumed = !t->xw.chain;/t->resumed = 1;/' main
mutant "a session of another host offered"    's/!strcmp(sess->host, host)/1/' main
mutant "an unchecked session resumed checked"  's/\&\& (flags \& MV_TLS_NOVERIFY || sess->data\[sizeof sess->data - 1\] != SESS_NOVERIFY)//' main
mutant "MV_TLS_KEEP keeps nothing"             's/\&\& !(flags \& MV_TLS_KEEP)) {/) {/' main
mutant "no .pem roots"                        's/^\t\tload_pems(t);/\t\t(void)load_pems;/' main
mutant "the seed file not written anew"       's/if (fd >= 0) { mv_write(fd, h, 32); mv_close(fd); }/(void)fd;/' main
mutant "a cut socket = a clean end"           's/if (r == 0) return fail(t, MV_TLS_TRUNCATED);/if (r == 0) return 1;/' main
mutant "a non-blocking read waits"            's/if (nonblock_ok \&\& !t->hs) return MV_EAGAIN;/(void)nonblock_ok;/' main
mutant "no break in the handshake"            's/if (!t->hs || !mv_signal_check(MV_SIG_BREAK)) return 0;/return 0;/' main
mutant "the break signal eaten"               's/mv_signal(mv_task_self(), MV_SIG_BREAK);/(void)0;/' main
mutant "a write not flushed"                  's/br_ssl_engine_flush(&t->sc.eng, 0);/(void)0;/' main
mutant "MONO buffer as two-way"               's/br_ssl_engine_set_buffer(e, t->iobuf, iolen, !(flags \& MV_TLS_MONO));/br_ssl_engine_set_buffer(e, t->iobuf, iolen, 1);/' main
mutant "the module's time not used"           's/now = nt;/(void)nt;/' clocknet --rtc "2020-01-01 00:00:00"
mutant "our close_notify to a closed socket: an error" 's/if (br_ssl_engine_current_state(e) \& BR_SSL_CLOSED \&\& br_ssl_engine_last_error(e) == BR_ERR_OK) continue;/(void)0;/' main
mutant "a NOVERIFY session kept"              's/if (sess \&\& (flags \& MV_TLS_NOVERIFY) \&\& !(flags \& MV_TLS_KEEP)) {/if (0) {/' main
mutant "no roots: still connects"             's/if (load_ta(t, \&built)) { roots_free(t); return fail(t, MV_TLS_ROOTS); }/load_ta(t, \&built);/' main
echo "n1tlsc: $n mutations of tls caught"
