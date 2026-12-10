#!/bin/bash
# О2.1: o2test must catch a libc whose state is not per task. Each mutation of the libc module's TLS
# glue (os/libc/tls.c) is built into the test and run in the emulator: it must report WRONG.
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
SDK=$(cd "$(dirname "$0")/../.." && pwd); O=$(realpath -m "$SDK/../build/o2")
T=$O/mut; mkdir -p "$T"
# each mutant in a build of its own (O2=$T/o2): the real one is never touched; the real table kept
n=0
mutant() {   # $1 = what, $2 = file of os/libc, $3 = sed expression
	mut_gate "$SDK/os/libc/$2" || return 0      # О9.8 (tests/mutgate.sh)
	rm -rf -- "${T:?}/libc"
	mkdir -p "$T/libc"
	cp "$SDK"/os/libc/* "$T/libc/"
	sed -i "$3" "$T/libc/$2"
	cmp -s "$SDK/os/libc/$2" "$T/libc/$2" && { echo "o2 mutants: '$1' changed nothing"; exit 1; }
	rm -rf -- "${T:?}/o2"
	# LIBCGUARD=: the guard refuses a static already; the run must see it too
	make -s -C "$SDK" LIBCSRC="$T/libc" O2="$T/o2" LIBCGUARD=: CDEF_FROM="$O/c.def" "$T/o2/o2test.mvx" >/dev/null 2>&1 || { echo "o2 mutants: '$1' does not build"; exit 1; }
	timeout 120 "$SDK/../src/emu/build/malvina-emu" --load "$T/o2/o2test.mvx" --frames 600 --quiet > "$T/out.txt" 2>&1 || true
	grep -qx 'O2TEST END 0 WRONG' "$T/out.txt" && { echo "o2 mutants: '$1' passed"; exit 1; }
	n=$((n + 1))
}
mutant "one TLS block for all tasks" tls.c 's|void \*tp = b + TP_OFFSET;|static void *shared; if (!shared) shared = b + TP_OFFSET; void *tp = shared;|'
mutant "the TLS block not given to the task" tls.c 's|\*(void \*\*)(\*(uint8_t \*\*)MV_KPUB_CUR + MV_KTASK_TLS) = tp;||'
mutant "the TLS block owned by the system" tls.c 's|if (!b) mv_task_exit(-2);|if (!b) mv_task_exit(-2);\n\tmv_mem_give(b, 0);|'
echo "o2 mutants: $n mutations of the libc TLS glue caught"
rm -rf -- "${T:?}"
