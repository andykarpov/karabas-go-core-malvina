#!/bin/bash
# О6.1 o6clock: the RTC empty for 300 ms after the start (--rtc-late); then the same test against a kernel
# that reads the RTC once only (it must fail).
#   run.sh <build dir> <emulator> <cross> "<cflags>" "<ld + flags>" "<objects>" "<libraries>"
set -e
. "$(dirname "$0")/../mutgate.sh"   # О9.8: which mutants run
D=$1; EMU=$2; CROSS=$3; KCFLAGS=$4; LDCMD=$5; OBJS=$6; LIBS=$7
HERE=$(cd "$(dirname "$0")" && pwd)
OS=$HERE/../../os
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
passes() {
	(cd "$T" && timeout 120 "$EMU" --load "$1" --rtc-late 300 --frames 300 --quiet --debug-fifo 8 > "$D/clock_out.txt" 2>&1) || true
	! grep -q '  WRONG$\|PANIC' "$D/clock_out.txt" && grep -qx 'O6CLOCK END 0 WRONG' "$D/clock_out.txt" && grep -qx 'KERNEL HALT 0' "$D/clock_out.txt"
}
passes "$D/o6clock.mvx" || { grep -v '^EMU ' "$D/clock_out.txt"; echo "o6clock: FAILED"; exit 1; }
grep -c ' ok$' "$D/clock_out.txt" | sed 's/^/o6clock: /; s/$/ checks ok/'
[ -n "$O4_NO_MUTANTS" ] && exit 0
mut_gate "$OS/kernel/obj.c" || exit 0      # О9.8 (tests/mutgate.sh)
sed 's/if (!clock_ok \&\& k_time() - clock_try_us >= CLOCK_RETRY_US) rtc_read();/(void)0;/' "$OS/kernel/obj.c" > "$T/obj.c"
cmp -s "$OS/kernel/obj.c" "$T/obj.c" && { echo "o6clock: mutation changed nothing"; exit 1; }
${CROSS}gcc $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/obj.o" "$T/obj.c"
objs=""; for o in $OBJS; do [ "$(basename "$o")" = obj.o ] && objs="$objs $T/obj.o" || objs="$objs $o"; done
$LDCMD -o "$T/m.elf" $objs $LIBS
python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
if passes "$T/m.mvx"; then echo "o6clock: mutation 'the RTC read once only' NOT caught"; exit 1; fi
echo "o6clock: 1 mutation of the clock caught"
