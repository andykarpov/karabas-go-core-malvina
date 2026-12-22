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
	(cd "$T" && timeout 120 "$EMU" --load "$1" --rtc-late 300 --rtc-jump 3600@3 --rtc-stop 50 --frames 4800 --quiet --debug-fifo 8 > "$D/clock_out.txt" 2>&1) || true
	! grep -q '  WRONG$\|PANIC' "$D/clock_out.txt" && grep -qx 'O6CLOCK END 0 WRONG' "$D/clock_out.txt" && grep -qx 'KERNEL HALT 0' "$D/clock_out.txt"
}
passes "$D/o6clock.mvx" || { grep -v '^EMU ' "$D/clock_out.txt"; echo "o6clock: FAILED"; exit 1; }
grep -c ' ok$' "$D/clock_out.txt" | sed 's/^/o6clock: /; s/$/ checks ok/'
[ -n "$O4_NO_MUTANTS" ] && exit 0
mut_gate "$OS/kernel/obj.c" || exit 0      # О9.8 (tests/mutgate.sh)
n=0
mutant() {   # $1 = what, $2 = sed script on kernel/obj.c
	sed "$2" "$OS/kernel/obj.c" > "$T/obj.c"
	cmp -s "$OS/kernel/obj.c" "$T/obj.c" && { echo "o6clock: mutation '$1' changed nothing"; exit 1; }
	${CROSS}gcc $KCFLAGS -Wno-error -w -I"$OS/kernel" -c -o "$T/obj.o" "$T/obj.c"
	objs=""; for o in $OBJS; do [ "$(basename "$o")" = obj.o ] && objs="$objs $T/obj.o" || objs="$objs $o"; done
	$LDCMD -o "$T/m.elf" $objs $LIBS
	python3 "$HERE/../../tools/mkmvx.py" "$T/m.elf" "$T/m.mvx" --cross "$CROSS" > /dev/null
	if passes "$T/m.mvx"; then echo "o6clock: mutation '$1' NOT caught"; exit 1; fi
	n=$((n + 1))
}
mutant "the RTC read once only"   's/^\tif (!clock_ok \&\& now - clock_try_us >= CLOCK_RETRY_US) rtc_read();/\tif (0) ;/'
mutant "the RTC not looked at again" 's/^\telse if (clock_ok \&\& now - clock_sync_us >= CLOCK_SYNC_US) rtc_sync(now);//'
mutant "a standing RTC taken"     's/^\tint same = rtc_off_ok \&\& d - rtc_off <= 1 \&\& rtc_off - d <= 1;/\tint same = 1;/'
echo "o6clock: $n mutations of the clock caught"
