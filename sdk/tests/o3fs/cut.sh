#!/bin/bash
# О3 o3cut: the power goes after the N-th sector write of tests/o3fs/cutmain.c, for N = 1, 1 + STEP, ...
# up to all of them; each image is checked on the host (cutcheck.py).
#   cut.sh <build dir> <emulator> [step]   (step 1: every sector write)
set -e
O3=$1; EMU=$2; STEP=${3:-1}
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
MODE=
run() {   # $1 = N (-1: no cut); the console in $T/out.txt; $MODE: more emulator options
	cp "$O3/disk.img" "$T/c.img"
	timeout 60 "$EMU" --load "$O3/o3cut.mvx" --disk "$T/c.img" $MODE --frames 900 --quiet --debug-fifo 8 --blk-cut "$1" > "$T/out.txt" 2>&1 || true
}
run -1
grep -qx 'O3CUT END 0' "$T/out.txt" || { cat "$T/out.txt"; echo "o3cut: the writes fail without a cut"; exit 1; }
W=$(sed -n 's/^BLK WRITES //p' "$T/out.txt")
python3 "$HERE/cutcheck.py" "$T/c.img" 7 || { echo "o3cut: wrong without a cut"; exit 1; }
# the checker itself: three broken images must be refused
export MTOOLS_SKIP_CHECK=1
cp "$T/c.img" "$T/b.img"; mdel -i "$T/b.img" ::w1.bin
python3 "$HERE/cutcheck.py" "$T/b.img" 7 > /dev/null && { echo "o3cut: a finished step's file missing, not seen"; exit 1; }
cp "$T/c.img" "$T/b.img"; printf 'x' > "$T/x"; mcopy -o -i "$T/b.img" "$T/x" ::w4.bin
python3 "$HERE/cutcheck.py" "$T/b.img" 7 > /dev/null && { echo "o3cut: a wrong file, not seen"; exit 1; }
cp "$T/c.img" "$T/b.img"
python3 - "$T/b.img" <<'PY'
import struct, sys
f = open(sys.argv[1], 'r+b'); bs = f.read(512)
spc, rsv, nf, ne, spf = bs[13], struct.unpack('<H', bs[14:16])[0], bs[16], struct.unpack('<H', bs[17:19])[0], struct.unpack('<H', bs[22:24])[0]
root = (rsv + nf * spf) * 512
f.seek(root); d = bytearray(f.read(ne * 32))
first = {}
for i in range(0, len(d), 32):                  # the second file takes the first one's clusters: cross-linked
    e = d[i:i + 32]
    if e[0] in (0, 0xE5) or e[11] & 0x18 or e[11] == 0x0F: continue
    if 'c' in first: d[i + 26:i + 28] = first['c']; break
    first['c'] = bytes(e[26:28])
f.seek(root); f.write(d)
PY
python3 "$HERE/cutcheck.py" "$T/b.img" 7 > /dev/null && { echo "o3cut: cross-linked files, not seen"; exit 1; }
cuts() {   # $1 = the first N
	n=0
	for ((N = $1; N < W; N += STEP)); do
		run "$N"
		grep -q "^BLK CUT after $N " "$T/out.txt" || { cat "$T/out.txt"; echo "o3cut: no cut at $N"; exit 1; }
		done=$(sed -n 's/^STEP \([0-9]\)$/\1/p' "$T/out.txt" | tail -1)
		python3 "$HERE/cutcheck.py" "$T/c.img" "${done:-0}" || { echo "o3cut: after $N of $W sector writes (step ${done:-0} done)$MODE"; exit 1; }
		n=$((n + 1))
	done
}
cuts 1
echo "o3cut: $n power cuts of $W sector writes: finished steps whole, the volume sound (3 broken images refused)"
# the two-disk mode of the firmware (О3.6, no SD2 card): the same writes, the cuts between the ones above
MODE="--sd2 none"
run -1
grep -qx 'O3CUT END 0' "$T/out.txt" && [ "$(sed -n 's/^BLK WRITES //p' "$T/out.txt")" = "$W" ] || { cat "$T/out.txt"; echo "o3cut: two disks: other writes"; exit 1; }
cuts $((STEP > 1 ? 2 : 1))
echo "o3cut: two-disk mode: $n power cuts, the same"
