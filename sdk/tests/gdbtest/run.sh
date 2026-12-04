#!/bin/bash
# О1.2 gdbtest: a live gdb-multiarch session against the emulator's gdb stub (src/emu/gdb.c) on the
# kernel test: a breakpoint in the first task, one in a second task, the tasks as gdb threads,
# a backtrace, a single step, a register of a task that is not on the CPU, continue to the end.
#   run.sh <emulator> <ktest.elf> <ktest.mvx> <out dir>
set -e
EMU=$1; ELF=$2; MVX=$3; OUT=$4
command -v gdb-multiarch >/dev/null || { echo "gdbtest: no gdb-multiarch"; exit 1; }
PORT=$((20000 + $$ % 10000))
timeout 120 "$EMU" --load "$MVX" --frames 600 --quiet --gdb $PORT > "$OUT/gdb_emu.txt" 2> "$OUT/gdb_emu_err.txt" &
EP=$!
for i in $(seq 50); do grep -q waiting "$OUT/gdb_emu_err.txt" 2>/dev/null && break; sleep 0.1; done
timeout 60 gdb-multiarch -nx -batch "$ELF" \
	-ex "target remote :$PORT" \
	-ex "break k_init_task" -ex "continue" \
	-ex "printf \"AT %s\\n\", \"init\"" -ex "p/x \$pc" \
	-ex "break pong" -ex "continue" \
	-ex "info threads" -ex "bt" \
	-ex "stepi" -ex "printf \"STEP \"" -ex "info symbol \$pc" \
	-ex "thread 2" -ex "printf \"OTHER %x\\n\", \$pc" -ex "info symbol \$pc" -ex "bt" \
	-ex "delete" -ex "continue" > "$OUT/gdb_session.txt" 2>&1 || true
wait $EP || true
S=$OUT/gdb_session.txt
ok=1
grep -q "hit Breakpoint 1, .*k_init_task" "$S" || { echo "gdbtest: no stop in k_init_task"; ok=0; }
grep -q "hit Breakpoint 2, .*pong" "$S" || { echo "gdbtest: no stop in pong"; ok=0; }
[ "$(grep -c '^[ *] *[0-9]\+ \+Thread ' "$S")" -ge 2 ] || { echo "gdbtest: fewer than 2 threads"; ok=0; }
python3 "$(dirname "$0")/ctrlc.py" "$EMU" "$MVX" $((PORT + 1)) "$OUT" || ok=0
grep -q "init, \(ready\|waiting\)" "$S" || { echo "gdbtest: init not shown as a task"; ok=0; }
grep -q "pong, running (on the CPU)" "$S" || { echo "gdbtest: pong not on the CPU"; ok=0; }
grep -q "^#0 .*pong" "$S" || { echo "gdbtest: no backtrace"; ok=0; }
grep -q "^STEP .*pong" "$S" || { echo "gdbtest: a step left pong (after info threads)"; ok=0; }
grep -q "^#1 .*k_init_task" "$S" || { echo "gdbtest: no backtrace of the waiting task"; ok=0; }
grep -q "^OTHER 1[0-9a-f]*" "$S" && ! grep -A1 "^OTHER" "$S" | grep -q "pong +" || { echo "gdbtest: the waiting task shows the wrong PC"; ok=0; }
grep -q "exited normally" "$S" || { echo "gdbtest: the program did not run to its end"; ok=0; }
grep -qx 'KTEST END 0 WRONG' "$OUT/gdb_emu.txt" || { echo "gdbtest: ktest under gdb failed"; ok=0; }
[ $ok = 1 ] || { cat "$S"; exit 1; }
echo "gdbtest: breakpoints in two tasks, threads, backtrace, step, Ctrl+C in the idle, run to the end: ok"
