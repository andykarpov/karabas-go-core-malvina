#!/bin/bash
# О5.5 o5sh: the shell in the emulator (tests/o5sh/shmain.c)
#   run.sh <build dir> <emulator>
set -e
O5=$1; EMU=$2
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
cp "$O5/disk.img" "$T/disk.img"
(cd "$T" && timeout "${O5_TIMEOUT:-300}" "$EMU" --load "$O5/o5sh.mvx" --disk "$T/disk.img" --frames 20000 --quiet --debug-fifo 8 > "$O5/sh_out.txt" 2>&1) || true
o=$O5/sh_out.txt
if ! { ! grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|CRASH' "$o" && ! grep -v '^O5SH END' "$o" | grep -q 'WRONG' && [ "$(grep -c '^O5SH END' "$o")" = 1 ] \
	&& grep -qx 'O5SH END 0 WRONG' "$o" && grep -qx 'KERNEL HALT 0' "$o"; }; then
	grep -v ' ok$' "$o"; echo "o5sh: FAILED"; exit 1
fi
echo "o5sh: $(grep -c ' ok$' "$o") checks ok"
grep '^cost\|^stack:' "$o" | sed 's/^/o5sh: /'
