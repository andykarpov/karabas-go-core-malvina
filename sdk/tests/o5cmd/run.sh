#!/bin/bash
# О5.6 o5cmd: the commands in the emulator (tests/o5cmd/cmdmain.c)
#   run.sh <build dir> <emulator>
set -e
O5=$1; EMU=$2
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$O5/disk.img" "$T/disk.img"
(cd "$T" && timeout "${O5_TIMEOUT:-300}" "$EMU" --load "$O5/o5cmd.mvx" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O5/cmd_out.txt" 2>&1) || true
o=$O5/cmd_out.txt
if ! { ! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH' "$o" && ! grep -v '^O5CMD END' "$o" | grep -q 'WRONG' && [ "$(grep -c '^O5CMD END' "$o")" = 1 ] \
	&& grep -qx 'O5CMD END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"; }; then
	grep -v ' ok$' "$o"; echo "o5cmd: FAILED"; exit 1
fi
echo "o5cmd: $(grep -c ' ok$' "$o") checks ok"
grep '^cost\|^stack:' "$o" | sed 's/^/o5cmd: /'
