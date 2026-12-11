#!/bin/bash
# Б2.1 b2load: the sound under load measured (tests/b2load/loadmain.c): a table, no pass / fail of its numbers.
#   run.sh <build dir> <emulator> <kernel test .mvx> <Play.mvx>
set -e
O4=$1; EMU=$2; TEST=$3; APP=$4
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
python3 "$HERE/mkfiles.py" "$T/snd" "$SDK/tests/o7mod/mkmod.py"
cp "$O4/font.img" "$T/disk.img"
mmd -i "$T/disk.img" ::Programs ::Snd 2>/dev/null || true
mcopy -i "$T/disk.img" "$APP" ::Programs/Play.mvx
mcopy -i "$T/disk.img" "$T/snd/long.mod" "$T/snd/long.wav" "$T/snd/long.mid" "$T/snd/big.bin" ::Snd/
(cd "$T" && timeout "${O4_TIMEOUT:-600}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 12000 ${B2_MHZ:+--mhz $B2_MHZ} --quiet --debug-fifo 8 \
	--midi "$T/midi.txt" > "$O4/b2load_out.txt" 2>&1) || true
o=$O4/b2load_out.txt
grep '^B2 ' "$o" | sed 's/^B2 /b2load: /'
grep -q '  WRONG$\|PANIC\|DEBUG FIFO' "$o" && { grep 'WRONG\|PANIC' "$o"; echo "b2load: FAILED"; exit 1; }
grep -qx 'B2LOAD END 0 WRONG' "$o" || { tail -20 "$o"; echo "b2load: FAILED"; exit 1; }
