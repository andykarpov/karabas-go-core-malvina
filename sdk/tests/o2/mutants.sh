#!/bin/bash
# О2.1: o2test must catch a libc whose state is not per task. Each mutation of the libc module's TLS
# glue is built into its own copy of the test and run in the emulator: it must report WRONG.
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd); O=$(realpath -m "$SDK/../build/o2")
T=$O/mut; mkdir -p "$T"
# always leave the real build behind, also when a mutation fails the script
trap 'rm -f "$O"/c.mvx "$O"/o2test.mvx; make -s -C "$SDK" "$O/o2test.mvx" >/dev/null 2>&1' EXIT
n=0
mutant() {   # $1 = what, $2 = file of tests/o2, $3 = sed expression
	cp -r "$SDK/tests/o2/." "$T/src/" 2>/dev/null || { mkdir -p "$T/src"; cp -r "$SDK/tests/o2/." "$T/src/"; }
	sed -i "$3" "$T/src/$2"
	cmp -s "$SDK/tests/o2/$2" "$T/src/$2" && { echo "o2 mutants: '$1' changed nothing"; exit 1; }
	rm -f "$O"/c.mvx "$O"/o2test.mvx
	make -s -C "$SDK" O2SRC="$T/src" "$O/o2test.mvx" >/dev/null 2>&1 || { echo "o2 mutants: '$1' does not build"; exit 1; }
	timeout 120 "$SDK/../src/emu/build/malvina-emu" --load "$O/o2test.mvx" --frames 600 --quiet > "$T/out.txt" 2>&1 || true
	grep -qx 'O2TEST END 0 WRONG' "$T/out.txt" && { echo "o2 mutants: '$1' passed"; exit 1; }
	n=$((n + 1))
}
mutant "one TLS block for all tasks" libc_tls.c 's|void \*tp = b + TP_OFFSET;|static void *shared; if (!shared) shared = b + TP_OFFSET; void *tp = shared;|'
mutant "the TLS block not given to the task" libc_tls.c 's|\*(void \*\*)(\*(uint8_t \*\*)MV_KPUB_CUR + MV_KTASK_TLS) = tp;||'
mutant "the TLS block owned by the system" libc_tls.c 's|if (!b) mv_task_exit(-2);|if (!b) mv_task_exit(-2); mv_mem_give(b, 0);|'
echo "o2 mutants: $n mutations of the libc TLS glue caught"
