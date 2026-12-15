#!/bin/bash
# О10.2 o10basic: basic.mvx in the emulator (tests/o10basic/basmain.c): the cases of tests/o10lang against the PC's
# references, -c / -l / -h, Ctrl+C, the stack, memory back, the costs; then broken copies of apps/basic/sys_mv.c
# (the part the PC does not test), each must fail.
#   run.sh <build dir> <emulator> "<make for a mutant: BAS_SRC=... BAS_OUT=...>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
O=$1; EMU=$2; MKMUT=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../../apps/basic
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
passes() {   # $1 = basic.mvx, $2 = the output
	cp "$O/disk.img" "$T/disk.img"
	mcopy -o -i "$T/disk.img" "$1" ::System/Bin/basic.mvx
	(cd "$T" && timeout "${O10_TIMEOUT:-300}" "$EMU" --load "$O/o10basic.mvx" --disk "$T/disk.img" --frames 30000 --quiet --debug-fifo 8 > "$2" 2>&1) || true
	! grep -aq 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH' "$2" && ! grep -av '^O10BASIC END' "$2" | grep -aq 'WRONG' \
		&& [ "$(grep -ac '^O10BASIC END' "$2")" = 1 ] && grep -aqx 'O10BASIC END 0 WRONG' "$2" && grep -aqx 'KERNEL HALT 0' "$2"
}
o=$O/basic_out.txt
if ! passes "$O/basic.mvx" "$o"; then grep -av ' ok$' "$o" | tail -40; echo "o10basic: FAILED"; exit 1; fi
echo "o10basic: $(grep -ac ' ok$' "$o") checks ok"
grep -a '^cost\|^stack:\|^memory:' "$o" | sed 's/^/o10basic: /'

n=0
mutant() {   # $1 = what, $2 = sed script on sys_mv.c
	mut_gate "$SRC/sys_mv.c" || return 0
	sed "$2" "$SRC/sys_mv.c" > "$T/sys_mv.c"
	cmp -s "$SRC/sys_mv.c" "$T/sys_mv.c" && { echo "o10basic: mutation '$1' changed nothing"; exit 1; }
	$MKMUT BAS_SRC="$T/sys_mv.c" BAS_OUT="$T/m" > "$T/mk.txt" 2>&1 || { cat "$T/mk.txt"; echo "o10basic: mutation '$1' not built"; exit 1; }
	if passes "$T/m.mvx" "$T/out.txt"; then echo "o10basic: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "Ctrl+C never seen"               's/int bsys_break(void) { return mv_signal_check(MV_SIG_BREAK) != 0; }/int bsys_break(void) { return 0; }/'
mutant "the watch never arms the hook"   's/void bsys_watch_start(lua_State \*L, void (\*arm)(lua_State \*L)) { __mv_lua_break_start(L, arm); }/void bsys_watch_start(lua_State *L, void (*arm)(lua_State *L)) { (void)L; (void)arm; }/'
mutant "SLEEP cut: not said"             's/		if (mv_sleep_us(k \* 1000u) == MV_EINTR) {/		if (mv_sleep_us(k * 1000u) == 12345) {/' 
mutant "SHELL: Ctrl+C not passed on"     's/		if (r == MV_EINTR || mv_signal_check(MV_SIG_BREAK)) mv_signal(t, MV_SIG_BREAK);/		(void)r;/'
mutant "INKEY\$: raw for the poll only (О10.5)" 's/^	return n;$/	bsys_cooked(); return n;/'
mutant "INKEY\$: never back to cooked"   's/		raw_on = 1;/		raw_on = 0;/'
echo "o10basic: $n mutants caught"
